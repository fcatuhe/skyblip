require "test_helper"

class OAuth::AuthorizationsControllerTest < ActionDispatch::IntegrationTest
  include ConnectingAgents

  test "the consent names the agent, the admin it reads as, and where it sends the code" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") { get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE)) }

    assert_response :success
    assert_select "h1", text: "Connect Claude Code"
    assert_select "strong", text: "francois@skyblip.test"
    assert_select ".admin-details dd", text: "this computer"
    assert_select "p", text: /send them to the AI provider it uses/
    assert_select "form[action=?] button", oauth_authorization_path, text: "Connect Claude Code"
  end

  test "a visitor signs in first, and comes back to the consent" do
    get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE))

    assert_redirected_to new_session_path
  end

  test "a user who is not an admin is refused, and nothing is granted" do
    sign_in_as users(:amelie)
    post oauth_authorization_path, params: consent_query(client_id: CLAUDE_CODE)

    assert_response :forbidden
    assert_empty OAuth::Grant.all
  end

  test "an admin demoted while approving is refused, and nothing is granted" do
    admin = users(:francois)
    sign_in_as admin

    once_the_client_is_read { User.find(admin.id).update!(role: :user) }

    assert_response :bad_request
    assert_select "p", text: /Only an admin who is signed in can connect an agent/
    assert admin.reload.user?
    assert_empty OAuth::Grant.all
  end

  test "a session ended by a new password while approving is refused, and nothing is granted" do
    admin = users(:francois)
    owners = admin.sessions.create!
    sign_in_as admin

    once_the_client_is_read do
      Current.set(session: owners) { User.find(admin.id).update!(password: "a-brand-new-password") }
    end

    assert_response :bad_request
    assert_equal [ owners ], admin.sessions.reload
    assert_empty OAuth::Grant.all
  end

  test "approving sends the code back to the agent with the state and skyBlip as the issuer" do
    answer = approve(client_id: CLAUDE_CODE)

    assert response.location.start_with?("http://127.0.0.1:53682/callback?")
    assert answer["code"].present?
    assert_equal "st4te", answer["state"]
    assert_equal "https://www.example.com", answer["iss"]
    assert_equal [ users(:francois) ], OAuth::Grant.all.map(&:user)
  end

  test "approving logs the redirect without the code" do
    log = logged_by_controllers { approve(client_id: CLAUDE_CODE) }

    assert_includes log, "code=[FILTERED]"
    assert_not_includes log, Rack::Utils.parse_query(URI(response.location).query).fetch("code")
  end

  test "approving the same agent twice keeps one connection" do
    2.times { approve(client_id: CLAUDE_CODE) }

    assert_equal 1, users(:francois).oauth_grants.count
  end

  test "cancelling tells the agent the person declined, and grants nothing" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      delete oauth_authorization_path, params: consent_query(client_id: CLAUDE_CODE)
    end

    assert_equal "access_denied", Rack::Utils.parse_query(URI(response.location).query)["error"]
    assert_empty OAuth::Grant.all
  end

  test "an invalid or private client_id is refused on skyBlip's page, and no client is saved" do
    sign_in_as users(:francois)
    [ "http://agents.example/client.json", "https://skyblip.eu/client.json", "https://127.0.0.1/client.json",
      "https://169.254.169.254/latest/meta-data", "https://claude.ai/oauth/../client.json" ].each do |client_id|
      get new_oauth_authorization_path(consent_query(client_id:))

      assert_response :bad_request, client_id
    end
    assert_empty OAuth::Client.all
  end

  test "any third-party client with a valid metadata document can ask for consent" do
    sign_in_as users(:francois)
    vcr("oauth/chatgpt.com") do
      get new_oauth_authorization_path(consent_query(client_id: "https://chatgpt.com/oauth/client.json",
                                                     redirect_uri: "https://chatgpt.com/connector_platform_oauth_redirect"))
    end

    assert_response :success
    assert_select "h1", text: "Connect ChatGPT"
    assert_select ".admin-details dd", text: "https://chatgpt.com/oauth/client.json"
    assert_select ".admin-details dd", text: "chatgpt.com"
  end

  test "the consent for Claude on the web says the code returns to claude.ai" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE, redirect_uri: HOSTED))
    end

    assert_select "h1", text: "Connect Claude"
    assert_select ".admin-details dd", text: "claude.ai"
  end

  test "a redirect_uri the client did not register is refused on skyBlip's page, not followed" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE, redirect_uri: "https://evil.example/cb"))
    end

    assert_response :bad_request
    assert_select "p", text: /redirect_uri is not one Claude Code registered/
  end

  test "a request without PKCE goes back to the agent as invalid_request" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE).except(:code_challenge))
    end

    answer = Rack::Utils.parse_query(URI(response.location).query)
    assert_equal "invalid_request", answer["error"]
    assert_equal "st4te", answer["state"]
  end

  test "a plain PKCE challenge goes back to the agent as invalid_request" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE, code_challenge: code_verifier,
                                                     code_challenge_method: "plain"))
    end

    assert_equal "invalid_request", Rack::Utils.parse_query(URI(response.location).query)["error"]
  end

  test "a response type other than code goes back to the agent as unsupported_response_type" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE, response_type: "token"))
    end

    assert_equal "unsupported_response_type", Rack::Utils.parse_query(URI(response.location).query)["error"]
  end

  test "a refusal for an unapproved client with an https redirect stays on skyBlip's page, not bouncing off-site" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE, redirect_uri: HOSTED, response_type: "token"))
    end

    assert_response :bad_request
    assert_nil response.headers["Location"]
    assert_select "p", text: /response_type=code alone/
  end

  test "a refusal for an already-approved client with an https redirect returns the OAuth error to it" do
    approve(client_id: CLAUDE, redirect_uri: HOSTED)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE, redirect_uri: HOSTED, response_type: "token"))
    end

    assert_equal "unsupported_response_type", Rack::Utils.parse_query(URI(response.location).query)["error"]
  end

  test "approving a token for another resource goes back to the agent as invalid_target, and grants nothing" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      post oauth_authorization_path, params: consent_query(client_id: CLAUDE_CODE, resource: "https://elsewhere.example/mcp")
    end

    answer = Rack::Utils.parse_query(URI(response.location).query)
    assert_equal "invalid_target", answer["error"]
    assert_nil answer["code"]
    assert_empty OAuth::Grant.all
  end

  test "a scope skyBlip does not grant goes back to the agent as invalid_scope" do
    sign_in_as users(:francois)
    vcr("oauth/claude.ai") do
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE, scope: "read write"))
    end

    assert_equal "invalid_scope", Rack::Utils.parse_query(URI(response.location).query)["error"]
  end

  private
    def once_the_client_is_read(&change)
      changed = false
      change_once = ->(*, payload) do
        if !changed && payload[:sql].include?(%(FROM "oauth_clients"))
          changed = true
          change.call
        end
      end

      ActiveSupport::Notifications.subscribed(change_once, "sql.active_record") do
        vcr("oauth/claude.ai") { post oauth_authorization_path, params: consent_query(client_id: CLAUDE_CODE) }
      end
      assert changed
    end
end
