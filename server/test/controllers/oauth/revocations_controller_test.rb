require "test_helper"

class OAuth::RevocationsControllerTest < ActionDispatch::IntegrationTest
  include ConnectingAgents

  test "an agent signing out revokes its access token" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_revocation_path, params: { token: tokens.fetch("access_token"), client_id: CLAUDE_CODE }

    assert_response :success
    mcp "tools/list", token: tokens.fetch("access_token")
    assert_response :unauthorized
  end

  test "an agent revoking its refresh token loses its access token too, and leaves Settings" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_revocation_path, params: { token: tokens.fetch("refresh_token"), client_id: CLAUDE_CODE }

    assert_response :success
    mcp "tools/list", token: tokens.fetch("access_token")
    assert_response :unauthorized
    assert_empty users(:francois).oauth_grants
  end

  test "a token sent in the query string is not revoked" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_revocation_path(token: tokens.fetch("access_token"), client_id: CLAUDE_CODE)

    mcp "tools/list", token: tokens.fetch("access_token")
    assert_response :success
  end

  test "a stranger gets 30 revocations a minute, then a 429" do
    30.times do
      post oauth_revocation_path, params: { token: "guess", client_id: CLAUDE_CODE }
      assert_response :success
    end

    post oauth_revocation_path, params: { token: "guess", client_id: CLAUDE_CODE }

    assert_response :too_many_requests
  end

  test "another client cannot revoke the token" do
    tokens = connect(client_id: CLAUDE_CODE)

    post oauth_revocation_path, params: { token: tokens.fetch("access_token"), client_id: CODEX }

    assert_response :success
    mcp "tools/list", token: tokens.fetch("access_token")
    assert_response :success
  end

  test "OAuth discovery and revocation endpoints set no analytics cookies" do
    was = Ahoy.api_only
    Ahoy.api_only = false
    browser_agent = { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    get "/.well-known/oauth-authorization-server", headers: browser_agent
    assert_response :success
    assert_nil response.headers["Set-Cookie"]

    get "/.well-known/oauth-protected-resource/admin/mcp", headers: browser_agent
    assert_response :success
    assert_nil response.headers["Set-Cookie"]

    post oauth_revocation_path, params: { token: "guess", client_id: CLAUDE_CODE }, headers: browser_agent
    assert_response :success
    assert_nil response.headers["Set-Cookie"]
  ensure
    Ahoy.api_only = was
  end

  test "OAuth discovery endpoints rate limit rotating IPv6 addresses within one /56 network" do
    %w[/.well-known/oauth-authorization-server /.well-known/oauth-protected-resource/admin/mcp].each_with_index do |path, offset|
      prefix = "2001:db8:#{(7 + offset).to_s(16)}"
      60.times do |index|
        get path, env: { "REMOTE_ADDR" => "#{prefix}:#{index.to_s(16)}::1" }
        assert_response :success
      end

      get path, env: { "REMOTE_ADDR" => "#{prefix}:ff::9" }
      assert_response :too_many_requests
      assert_equal "60", response.headers["Retry-After"]

      get path, env: { "REMOTE_ADDR" => "#{prefix}:100::1" }
      assert_response :success
    end
  end
end
