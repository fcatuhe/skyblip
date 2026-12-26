require "test_helper"

class Briefing::ReleasesControllerTest < ActionDispatch::IntegrationTest
  BROWSER = "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"

  test "the catalog lists every product's builds, for five minutes, in the reader's language" do
    vcr("github/releases") { get "/briefing/releases.json" }

    assert_response :success
    assert_equal "application/json", response.media_type
    assert_equal "max-age=300, public", response.headers["Cache-Control"]
    assert_equal "Accept-Language, Cookie", response.headers["Vary"]
    assert_equal %w[go bravo skypost], response.parsed_body["products"].keys
    go = response.parsed_body.dig("products", "go", "artifacts", "uf2", "latest", "development")
    assert_equal [ "dev-1765", "/releases/dev-1765/skyblip-go-dev-1765.uf2" ], go.values_at("tag", "url")
    assert_nil response.parsed_body.dig("products", "skypost", "artifacts", "factory", "latest", "development")
  end

  test "every URL in the catalog is one the release assets are served at" do
    vcr("github/releases") { get "/briefing/releases.json" }

    urls = response.parsed_body["products"].values.flat_map { |product| product["artifacts"].values.flat_map { it["builds"] } }.map { it["url"] }
    assert_not_empty urls
    urls.each { assert_equal "releases/assets", Rails.application.routes.recognize_path(it)[:controller], it }
  end

  test "the catalog says it is unavailable when GitHub is, and is not cached" do
    vcr("github/unavailable") { get "/briefing/releases.json" }

    assert_response :service_unavailable
    assert_equal({ "error" => "unavailable" }, response.parsed_body)
    assert_not_includes response.headers["Cache-Control"].to_s, "public"
  end

  test "reading the catalog sets no cookie and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    vcr("github/releases") { get "/briefing/releases.json", headers: { "User-Agent" => BROWSER } }

    assert_response :success
    assert_nil response.headers["Set-Cookie"]
    assert_equal [ 0, 0 ], [ Ahoy::Visit.count, Ahoy::Event.count ]
  ensure
    Ahoy.api_only = was
  end
end
