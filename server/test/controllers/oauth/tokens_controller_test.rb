require "test_helper"

class OAuth::TokensControllerTest < ActionDispatch::IntegrationTest
  include ConnectingAgents

  test "a code redeems once for an access token and a refresh token, never cached" do
    tokens = connect(client_id: CLAUDE_CODE)

    assert_response :success
    assert_equal "no-store", response.headers["Cache-Control"]
    assert_equal "Bearer", tokens["token_type"]
    assert_equal OAuth::Grant::ACCESS_LIFETIME.to_i, tokens["expires_in"]
    assert tokens["refresh_token"].present?
  end

  test "a token exchange logs neither the code nor the verifier" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    log = logged_by_controllers { redeem code, client_id: CLAUDE_CODE }

    assert_response :success
    assert_includes log, %("code" => "[FILTERED]")
    assert_not_includes log, code
    assert_not_includes log, code_verifier
  end

  test "a token request with its parameters in the query string is refused, and the code stays unspent" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    post oauth_token_path(grant_type: "authorization_code", code:, client_id: CLAUDE_CODE, redirect_uri: LOOPBACK,
                          code_verifier:)
    assert_response :bad_request

    assert redeem(code, client_id: CLAUDE_CODE).key?("access_token")
  end

  test "a code_verifier that does not match the challenge is refused" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    redeem code, client_id: CLAUDE_CODE, verifier: SecureRandom.urlsafe_base64(48)

    assert_response :bad_request
    assert_equal "invalid_grant", response.parsed_body["error"]
  end

  test "a code redeemed twice is refused, and the connection it gave is revoked" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")
    first = redeem(code, client_id: CLAUDE_CODE)

    redeem code, client_id: CLAUDE_CODE

    assert_equal "invalid_grant", response.parsed_body["error"]
    mcp "tools/list", token: first.fetch("access_token")
    assert_response :unauthorized
    assert_empty users(:francois).oauth_grants
  end

  test "a spent code presented without its verifier is refused, and the tokens it gave keep working" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")
    first = redeem(code, client_id: CLAUDE_CODE)

    redeem code, client_id: CLAUDE_CODE, verifier: SecureRandom.urlsafe_base64(48)

    assert_equal "invalid_grant", response.parsed_body["error"]
    mcp "tools/list", token: first.fetch("access_token")
    assert_response :success
  end

  test "a code redeemed by another client is refused" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    redeem code, client_id: CODEX

    assert_equal "invalid_grant", response.parsed_body["error"]
  end

  test "a code redeemed with another redirect_uri than the one it was sent to is refused, and stays unspent" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    redeem code, client_id: CLAUDE_CODE, redirect_uri: "http://127.0.0.1:53682/elsewhere"
    assert_equal "invalid_grant", response.parsed_body["error"]

    assert redeem(code, client_id: CLAUDE_CODE).key?("access_token")
  end

  test "a code redeemed after its minute is refused" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    travel OAuth::Code::LIFETIME + 1.second do
      redeem code, client_id: CLAUDE_CODE
    end

    assert_equal "invalid_grant", response.parsed_body["error"]
  end

  test "a refresh token rotates: it gives new tokens once" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                     client_id: CLAUDE_CODE }

    assert_response :success
    assert_not_equal tokens.fetch("refresh_token"), response.parsed_body.fetch("refresh_token")
  end

  test "a refresh token presented by another client is refused, and still rotates for its own" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"), client_id: CODEX }
    assert_equal "invalid_grant", response.parsed_body["error"]

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                     client_id: CLAUDE_CODE }
    assert_response :success
  end

  test "an access token renews nothing, and a refresh token opens no door at /admin/mcp" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("access_token"),
                                     client_id: CLAUDE_CODE }
    assert_equal "invalid_grant", response.parsed_body["error"]

    mcp "tools/list", token: tokens.fetch("refresh_token")
    assert_response :unauthorized
  end

  test "a refresh token used twice revokes the connection" do
    tokens = connect(client_id: CLAUDE_CODE)
    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                     client_id: CLAUDE_CODE }

    assert_event_reported "oauth_token.refused", payload: { error: "invalid_grant", grant_type: "refresh_token" } do
      post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                       client_id: CLAUDE_CODE }
    end

    assert_equal "invalid_grant", response.parsed_body["error"]
    assert_empty users(:francois).oauth_grants
  end

  test "refreshing never stretches a connection past its approval, the admin approves again" do
    tokens = connect(client_id: CLAUDE_CODE)

    4.times do
      travel 7.days
      post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                       client_id: CLAUDE_CODE }
      tokens = response.parsed_body
      assert_response :success
    end

    travel_to OAuth::Grant.sole.approved_at + OAuth::Grant::APPROVAL_LIFETIME + 1.minute
    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                     client_id: CLAUDE_CODE }
    assert_equal "invalid_grant", response.parsed_body["error"]
    mcp "tools/list", token: tokens.fetch("access_token")
    assert_response :unauthorized
  end

  test "an access token never outlives the approval either, and says so in expires_in" do
    tokens = connect(client_id: CLAUDE_CODE)
    approval_ends = OAuth::Grant.sole.approved_at + OAuth::Grant::APPROVAL_LIFETIME

    travel_to approval_ends - 1.minute
    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                     client_id: CLAUDE_CODE }
    assert_operator response.parsed_body.fetch("expires_in"), :<=, 60

    travel 2.minutes
    mcp "tools/list", token: response.parsed_body.fetch("access_token")
    assert_response :unauthorized
  end

  test "approving again renews the connection for another approval lifetime" do
    connect(client_id: CLAUDE_CODE)

    travel OAuth::Grant::APPROVAL_LIFETIME - 1.day
    tokens = connect(client_id: CLAUDE_CODE)
    travel 2.days

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                     client_id: CLAUDE_CODE }
    assert_response :success
  end

  test "a token for another resource is refused as invalid_target" do
    code = approve(client_id: CLAUDE_CODE).fetch("code")

    post oauth_token_path, params: { grant_type: "authorization_code", code:, client_id: CLAUDE_CODE,
                                     redirect_uri: LOOPBACK, code_verifier:, resource: "https://elsewhere.example/mcp" }

    assert_equal "invalid_target", response.parsed_body["error"]
  end

  test "issued tokens keep working and refreshing when a cached client's metadata endpoint goes down, while new consent fails" do
    tokens = connect(client_id: CLAUDE_CODE)
    stub_request(:get, CLAUDE_CODE).to_return(status: 503)

    travel 6.minutes do
      mcp "tools/list", token: tokens.fetch("access_token")
      assert_response :success

      post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: tokens.fetch("refresh_token"),
                                       client_id: CLAUDE_CODE }
      assert_response :success

      sign_in_as users(:francois)
      get new_oauth_authorization_path(consent_query(client_id: CLAUDE_CODE))
      assert_response :bad_request
    end
  end

  test "a stranger gets 30 token requests a minute, then a 429 that says when to come back" do
    30.times do
      post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: "guess", client_id: CLAUDE_CODE }
      assert_equal "invalid_grant", response.parsed_body["error"]
    end

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: "guess", client_id: CLAUDE_CODE }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
  end

  test "a grant type skyBlip does not take is refused" do
    assert_event_reported "oauth_token.refused", payload: { error: "unsupported_grant_type", grant_type: "other" } do
      post oauth_token_path, params: { grant_type: "client_credentials", client_id: CLAUDE_CODE }
    end

    assert_response :bad_request
    assert_equal "unsupported_grant_type", response.parsed_body["error"]
  end

  test "token responses set no analytics cookies" do
    was = Ahoy.api_only
    Ahoy.api_only = false

    post oauth_token_path, params: { grant_type: "refresh_token", refresh_token: "guess", client_id: CLAUDE_CODE },
      headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    assert_response :bad_request
    assert_nil response.headers["Set-Cookie"]
  ensure
    Ahoy.api_only = was
  end
end
