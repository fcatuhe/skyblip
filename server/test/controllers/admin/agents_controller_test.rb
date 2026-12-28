require "test_helper"

class Admin::AgentsControllerTest < ActionDispatch::IntegrationTest
  include ConnectingAgents

  test "sends a visitor to sign-in and forbids a user who is not an admin" do
    connect(client_id: CLAUDE_CODE)
    grant = OAuth::Grant.sole

    delete session_path
    get admin_agents_path
    assert_redirected_to new_session_path

    delete admin_agent_path(grant)
    assert_redirected_to new_session_path
    assert OAuth::Grant.exists?(grant.id)

    sign_in_as users(:amelie)
    get admin_agents_path
    assert_response :forbidden

    delete admin_agent_path(grant)
    assert_response :forbidden
    assert OAuth::Grant.exists?(grant.id)
  end

  test "lists the connected agents, and disconnecting one ends its access" do
    tokens = connect(client_id: CLAUDE_CODE)

    get admin_agents_path
    assert_select "tbody th", text: "Claude Code"

    delete admin_agent_path(OAuth::Grant.sole)
    assert_redirected_to admin_agents_path
    mcp "tools/list", token: tokens.fetch("access_token")
    assert_response :unauthorized
  end
end
