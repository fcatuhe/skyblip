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
end
