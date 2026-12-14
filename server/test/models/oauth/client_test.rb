require "test_helper"

class OAuth::ClientTest < ActiveSupport::TestCase
  test "only a valid https client metadata URL outside skyBlip is accepted" do
    [ "http://claude.ai/oauth/claude-code-client-metadata", "https://claude.ai", "https://claude.ai?a=1",
      "https://user@claude.ai/client.json", "https://@claude.ai/client.json", "https://claude.ai/client.json#frag",
      "https://claude.ai/client.json#", "https://claude.ai/./client.json", "https://claude.ai/oauth/../client.json",
      "https://claude.ai/%2e%2e/client.json", "https://claude.ai./client.json", "https://claude.ai\\client.json",
      "https://claude.ai/client.json\n", "https://claude.ai/#{"a" * 1020}", "https://skyblip.eu/client.json",
      "https://www.example.com/client.json", "not a url", nil ].each do |document_url|
      error = assert_raises(OAuth::Error, document_url.inspect) { OAuth::Client.identified_by(document_url) }
      assert_equal "invalid_client", error.code
    end
  end

  test "a client stays cached until its Cache-Control expiry, then is fetched again" do
    client = vcr("oauth/claude.ai") { OAuth::Client.identified_by(ConnectingAgents::CLAUDE_CODE) }
    assert_equal "Claude Code", client.name
    assert_in_delta 5.minutes.from_now, client.expires_at, 2

    client.update! name: "Renamed since"
    assert_equal "Renamed since", OAuth::Client.identified_by(ConnectingAgents::CLAUDE_CODE).name

    travel 5.minutes + 1.second do
      assert_equal "Claude Code", vcr("oauth/claude.ai") { OAuth::Client.identified_by(ConnectingAgents::CLAUDE_CODE) }.name
    end
  end

  test "a loopback redirect matches on any port, and on nothing else" do
    client = native_client

    assert client.redirects_to?("http://127.0.0.1:53682/callback")
    assert client.redirects_to?("http://localhost/callback")
    assert client.redirects_to?("http://[::1]:53682/callback")
    assert_not client.redirects_to?("http://127.0.0.1:53682/elsewhere")
    assert_not client.redirects_to?("http://localhost:3000/callback?then=https://evil.example")
    assert_not client.redirects_to?("https://127.0.0.1/callback")
    assert_not client.redirects_to?("http://evil@127.0.0.1/callback")
    assert_not client.redirects_to?(nil)
  end

  test "a hosted redirect matches exactly" do
    client = native_client(redirect_uris: %w[https://claude.ai/api/mcp/auth_callback])

    assert client.redirects_to?("https://claude.ai/api/mcp/auth_callback")
    assert_not client.redirects_to?("https://claude.ai/api/mcp/auth_callback/")
    assert_not client.redirects_to?("https://claude.ai:444/api/mcp/auth_callback")
  end

  private
    def native_client(redirect_uris: %w[http://localhost/callback http://127.0.0.1/callback http://[::1]/callback])
      OAuth::Client.create! document_url: ConnectingAgents::CLAUDE_CODE, name: "Claude Code",
                            redirect_uris:, fetched_at: Time.current, expires_at: 1.day.from_now
    end
end
