require "test_helper"
require_relative "../../test_helpers/release_entries"

class Briefing::ReleasesControllerTest < ActionDispatch::IntegrationTest
  include ReleaseEntries

  BROWSER = "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"

  test "each product release endpoint returns latest per signing key, cached for one minute, never offering branch or factory files" do
    prod_sha = "a" * 64
    dev_sha = "b" * 64
    branch_sha = "c" * 64
    go_sha = "0" * 64
    releases_json = [
      {
        "tag_name" => "dev-4002-feat-x", "name" => "skyBlip dev 0.9.1+4002", "prerelease" => true, "draft" => false,
        "created_at" => "2026-12-27T00:00:00Z", "body" => "",
        "assets" => [ { "name" => "skypost-deck-dev-4002-feat-x.signed.bin", "size" => 512000, "digest" => "sha256:#{branch_sha}" } ]
      },
      {
        "tag_name" => "dev-4001", "name" => "skyBlip dev 0.9.1+4001", "prerelease" => true, "draft" => false,
        "created_at" => "2026-12-26T00:00:00Z", "body" => "",
        "assets" => [ { "name" => "skypost-deck-dev-4001.signed.bin", "size" => 510000, "digest" => "sha256:#{dev_sha}" } ]
      },
      {
        "tag_name" => "v0.9.0", "name" => "skyBlip 0.9.0+4000", "prerelease" => false, "draft" => false,
        "created_at" => "2026-12-25T00:00:00Z", "body" => "",
        "assets" => [
          { "name" => "skyblip-go-0.9.0.signed.bin", "size" => 400000, "digest" => "sha256:#{go_sha}" },
          { "name" => "skypost-deck-0.9.0.factory.bin", "size" => 650000, "digest" => "sha256:#{"1" * 64}" },
          { "name" => "skypost-deck-0.9.0.signed.bin", "size" => 500000, "digest" => "sha256:#{prod_sha}" }
        ]
      }
    ].to_json

    stub_request(:get, Release::API_URL).to_return(status: 200, body: releases_json)

    [ "/briefing/releases/skypost", "/briefing/releases/skypost.json" ].each do |path|
      get path

      assert_response :success
      assert_equal "application/json", response.media_type
      assert_equal "max-age=60, public", response.headers["Cache-Control"]
      assert_equal({
        "product" => "skypost",
        "latest" => {
          "production" => { "version" => "0.9.0+4000", "size" => 500000, "sha256" => prod_sha, "url" => "http://www.example.com/releases/v0.9.0/skypost-deck-0.9.0.signed.bin" },
          "development" => { "version" => "0.9.1+4001", "size" => 510000, "sha256" => dev_sha, "url" => "http://www.example.com/releases/dev-4001/skypost-deck-dev-4001.signed.bin" }
        }
      }, response.parsed_body)
    end

    get "/briefing/releases/go"
    assert_response :success
    assert_equal "http://www.example.com/releases/v0.9.0/skyblip-go-0.9.0.signed.bin", response.parsed_body.dig("latest", "production", "url")
    assert_equal "releases/assets", Rails.application.routes.recognize_path(URI(response.parsed_body.dig("latest", "production", "url")).path)[:controller]

    get briefing_installer_path
    assert_select "[data-installer=skypost] option:first-child[value='/releases/v0.9.0/skypost-deck-0.9.0.factory.bin'][data-sha256='#{"1" * 64}'][data-track=release]"
  end

  test "the release endpoint stays under 1,000 bytes whatever the release history, and says null for a track with no build" do
    long = "x" * 90
    history = (1..100).map do |number|
      release_entry("dev-#{5000 + number}", build: "0.9.1+#{5000 + number}", at: (Time.utc(2026, 12, 1) + number.hours).iso8601,
        assets: [ "skypost-deck-#{long}-#{number}.signed.bin", "skypost-deck-#{long}-#{number}.factory.bin" ])
    end
    stub_request(:get, Release::API_URL).to_return(status: 200, body: history.to_json)

    get "/briefing/releases/skypost"

    assert_response :success
    assert_operator response.body.bytesize, :<, 1000
    assert_nil response.parsed_body.fetch("latest").fetch("production")
    assert_equal "0.9.1+5100", response.parsed_body.dig("latest", "development", "version")

    stable = release_entry("v0.9.0", build: "0.9.0+4000", assets: [ "skypost-deck-#{long}.signed.bin" ])
    stub_request(:get, Release::API_URL).to_return(status: 200, body: [ stable, *history ].to_json)
    get "/briefing/releases/skypost"

    assert_equal %w[0.9.0+4000 0.9.1+5100], response.parsed_body["latest"].values_at("production", "development").map { it["version"] }
    assert_operator response.body.bytesize, :<, 1000
  end

  test "removed manifest and unknown product paths return 404" do
    %w[/briefing/releases.json /briefing/skypost/manifest /briefing/releases/router].each do |path|
      get path
      assert_response :not_found, path
    end
  end

  test "the release endpoint says it is unavailable when GitHub is, and is not cached" do
    vcr("github/unavailable") { get "/briefing/releases/skypost" }

    assert_response :service_unavailable
    assert_equal({ "error" => "unavailable" }, response.parsed_body)
    assert_not_includes response.headers["Cache-Control"].to_s, "public"
  end

  test "reading the release endpoint sets no cookie and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    vcr("github/releases") { get "/briefing/releases/go", headers: { "User-Agent" => BROWSER } }

    assert_response :success
    assert_nil response.headers["Set-Cookie"]
    assert_equal [ 0, 0 ], [ Ahoy::Visit.count, Ahoy::Event.count ]
  ensure
    Ahoy.api_only = was
  end
end
