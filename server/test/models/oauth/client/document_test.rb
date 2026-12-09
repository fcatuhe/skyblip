require "test_helper"

class OAuth::Client::DocumentTest < ActiveSupport::TestCase
  URL = "https://pi.dev/oauth/client.json"

  test "a document keeps loopback and https redirects, and drops plain http, custom schemes, fragments, userinfo and own host" do
    document = OAuth::Client::Document.new(URL, metadata(redirect_uris: [
      "http://127.0.0.1/callback", "http://[::1]/callback", "https://claude.ai/api/mcp/auth_callback",
      "https://app.example/cb", "http://evil.example/cb", "app://cb", "javascript:alert(1)",
      "https://user@app.example/cb", "https://app.example/cb#frag", "https://skyblip.eu/cb", "https://www.example.com/cb"
    ]))

    assert_equal %w[http://127.0.0.1/callback http://[::1]/callback https://claude.ai/api/mcp/auth_callback https://app.example/cb],
      document.redirect_uris
    assert_equal "pi", document.name
  end

  test "a document is refused when it names another client, holds a secret or private JWK, is not public, has no name or no usable redirect" do
    [ metadata(client_id: "https://pi.dev/oauth/other.json"), metadata(token_endpoint_auth_method: "client_secret_basic"),
      metadata(token_endpoint_auth_method: nil), metadata(token_endpoint_auth_methods_supported: %w[private_key_jwt]),
      metadata(client_secret: "shh"), metadata(client_secret_expires_at: 0),
      metadata(jwks: { "keys" => [ { "kty" => "EC", "d" => "secret" } ] }),
      metadata(jwks: { "keys" => [ { "kty" => "oct", "k" => "secret" } ] }),
      metadata(client_name: ""), metadata(client_name: 123),
      metadata(redirect_uris: %w[http://evil.example/cb app://cb]), [ "not", "an", "object" ] ].each do |refused|
      assert_raises(OAuth::Error, refused.inspect) { OAuth::Client::Document.new(URL, refused) }
    end
  end

  test "ChatGPT's web document is accepted because token_endpoint_auth_methods_supported includes none" do
    document = vcr("oauth/chatgpt.com") { OAuth::Client::Document.fetch("https://chatgpt.com/oauth/client.json") }

    assert_equal "ChatGPT", document.name
    assert_equal %w[https://chatgpt.com/connector_platform_oauth_redirect], document.redirect_uris
  end

  test "a non-https client_uri is ignored" do
    document = OAuth::Client::Document.new(URL, metadata(client_uri: "javascript:alert(1)"))

    assert_nil document.client_uri
  end

  private
    def metadata(**overrides)
      { "client_id" => URL, "client_name" => "pi", "redirect_uris" => %w[http://127.0.0.1/callback],
        "token_endpoint_auth_method" => "none" }.merge(overrides.stringify_keys)
    end
end
