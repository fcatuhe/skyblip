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
end
