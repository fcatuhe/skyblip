require "test_helper"

class AiCatalogsControllerTest < ActionDispatch::IntegrationTest
  test "the ARD manifest points at the public MCP server's card with representative queries, and matches the legacy path" do
    get "/.well-known/ard.json"

    assert_response :success
    assert_equal "application/ai-catalog+json", response.media_type
    ard_body = response.body
    catalog = JSON.parse(ard_body)
    assert_equal "0.9", catalog["specVersion"]
    entry = catalog["entries"].sole
    assert_equal [ "urn:air:skyblip.eu:website:mcp", "application/mcp-server-card+json" ], entry.values_at("identifier", "type")
    assert_includes 2..5, entry["representativeQueries"].size
    assert entry["representativeQueries"].all? { it.is_a?(String) && it.present? }

    get "/.well-known/ai-catalog.json"
    assert_response :success
    assert_equal ard_body, response.body

    get URI(entry["url"]).path
    assert_equal "https://skyblip.eu/mcp", JSON.parse(response.body)["remotes"].sole["url"]
  end

  test "another well-known address still answers empty" do
    get "/.well-known/nothing-here"

    assert_response :no_content
  end

  test "a publicly cached catalog sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    %w[/.well-known/ard.json /.well-known/ai-catalog.json].each do |path|
      get path, headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

      assert_response :success
      assert_includes response.headers["Cache-Control"], "public"
      assert_nil response.headers["Set-Cookie"]
    end

    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    60.times do |index|
      get "/.well-known/ard.json", env: { "REMOTE_ADDR" => "2001:db8:5:#{index.to_s(16)}::1" }
      assert_response :success
    end

    get "/.well-known/ai-catalog.json", env: { "REMOTE_ADDR" => "2001:db8:5:ff::9" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    get "/.well-known/ard.json", env: { "REMOTE_ADDR" => "2001:db8:5:100::1" }
    assert_response :success
  end
end
