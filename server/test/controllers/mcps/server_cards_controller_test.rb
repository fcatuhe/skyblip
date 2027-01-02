require "test_helper"
require "json_schemer"

class Mcps::ServerCardsControllerTest < ActionDispatch::IntegrationTest
  test "the server card is valid, and names the server as it introduces itself once connected" do
    get mcp_server_card_path

    assert_response :success
    assert_equal "application/mcp-server-card+json", response.media_type
    card = JSON.parse(response.body)
    assert_empty schema.validate(card).map { it["error"] }
    assert_equal [ "https://skyblip.eu/mcp", "streamable-http" ], card["remotes"].sole.values_at("url", "type")

    post mcp_path, params: { jsonrpc: "2.0", id: 1, method: "initialize",
                             params: { protocolVersion: "2025-06-18", capabilities: {}, clientInfo: { name: "test", version: "1" } } }.to_json,
      headers: { "Content-Type" => "application/json", "Accept" => "application/json, text/event-stream" }
    assert_equal card.slice("name", "version", "title"), response.parsed_body.dig("result", "serverInfo").slice("name", "version", "title")
  end

  test "a browser may read the card, and a client that holds it is told it has not changed" do
    get mcp_server_card_path

    assert_equal "*", response.headers["Access-Control-Allow-Origin"]
    assert_equal "max-age=3600, public", response.headers["Cache-Control"]
    etag = response.headers["ETag"]

    get mcp_server_card_path, headers: { "If-None-Match" => etag }
    assert_response :not_modified
  end

  test "a browser's preflight for the card is allowed with If-None-Match" do
    process :options, mcp_server_card_path, headers: { "Origin" => "https://client.example", "Access-Control-Request-Method" => "GET",
                                                       "Access-Control-Request-Headers" => "if-none-match" }

    assert_response :no_content
    assert_equal [ "*", "GET", "Content-Type, If-None-Match" ],
      response.headers.values_at("Access-Control-Allow-Origin", "Access-Control-Allow-Methods", "Access-Control-Allow-Headers")
  end

  test "a publicly cached server card sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    get mcp_server_card_path,
      headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    60.times do |index|
      get mcp_server_card_path, env: { "REMOTE_ADDR" => "2001:db8:6:#{index.to_s(16)}::1" }
      assert_response :success
    end

    get mcp_server_card_path, env: { "REMOTE_ADDR" => "2001:db8:6:ff::9" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    get mcp_server_card_path, env: { "REMOTE_ADDR" => "2001:db8:6:100::1" }
    assert_response :success
  end

  private
    def schema = JSONSchemer.schema(file_fixture("mcp/server-card.schema.json").read).ref("#/$defs/ServerCard")
end
