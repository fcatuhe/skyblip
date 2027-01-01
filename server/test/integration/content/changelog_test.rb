require "test_helper"
require_relative "../../test_helpers/release_entries"

class Content::ChangelogTest < ActionDispatch::IntegrationTest
  include ReleaseEntries

  test "every localized What's new page renders stable firmware releases and site entries with the Roadmap subnav" do
    VCR.use_cassette("github/simulator", allow_playback_repeats: true) do
      Content::Changelog::SLUGS.each do |locale, _slug|
        path = Content::Changelog.path_for(locale)
        get path

        assert_response :success, path
        assert_select "html[lang=?]", locale.to_s
        assert_select ".device-tabs a[aria-current=page][href=?]", path
        roadmap_path = Content::Page.find_by(base_slug: "roadmap", locale:).url_path
        assert_select ".device-tabs a[href=?]", roadmap_path
        assert_select ".release-entry", minimum: 2
        assert_no_match(/\bdev-\d+\b/, response.body)
        assert_select "link[rel=canonical][href=?]", Content.canonical_url(path)
        assert_select "link[rel=alternate][hreflang=fr][href=?]", Content.canonical_url("/fr/nouveautes")
        assert_select "link[rel=alternate][hreflang=en][href=?]", Content.canonical_url("/whats-new")
      end
    end
  end

  test "What's new still renders site entries and a GitHub fallback when GitHub releases are unavailable" do
    Rails.cache.clear
    VCR.use_cassette("github/unavailable") do
      get "/fr/nouveautes"

      assert_response :success
      assert_select ".changelog-notice a[href='https://github.com/fcatuhe/skyblip/releases']"
      assert_select ".release-entry", minimum: 1
    end
  end

  test "roadmap pages carry the two-tab What's new and Roadmap subnav" do
    { "/roadmap" => "/whats-new", "/fr/a-venir" => "/fr/nouveautes" }.each do |roadmap, changelog|
      get roadmap

      assert_response :success
      assert_select ".device-tabs a[aria-current=page][href=?]", roadmap
      assert_select ".device-tabs a[href=?]", changelog
    end
  end

  test "a release with both skyBlip and skyPost notes groups them under subheadings inside one card, while a skyBlip-only release stays flat" do
    Rails.cache.clear
    entries = [
      release_entry("v0.8.6", build: "0.8.6+4320", at: "2027-01-01T12:00:00Z", body: "## What's new\n\n### skyBlip\n\n- USB cable link.\n\n### skyPost\n\n- METAR QNH page.\n"),
      release_entry("v0.8.5", build: "0.8.5+3795", at: "2026-12-23T12:00:00Z", body: "## What's new\n\n- Three front light levels.\n")
    ]
    stub_request(:get, Release::API_URL).to_return(status: 200, body: entries.to_json)

    get "/whats-new"

    assert_response :success
    cards = css_select(".release-entry")
    split_card = cards.find { |card| card.text.include?("skyBlip 0.8.6") }
    flat_card = cards.find { |card| card.text.include?("skyBlip 0.8.5") }
    assert_equal %w[skyBlip skyPost], split_card.css("h3").map(&:text)
    assert_equal "Firmware", split_card.at_css(".release-badge").text.strip
    assert_includes split_card.text, "USB cable link."
    assert_includes split_card.text, "METAR QNH page."
    assert_empty flat_card.css("h3")
    assert_equal "Firmware Go & Bravo", flat_card.at_css(".release-badge").text.strip
    assert_includes flat_card.text, "Three front light levels."
  end

  test "a What's new slug in the wrong locale is not recognized" do
    %w[/fr/whats-new /nouveautes /de/whats-new].each do |path|
      assert_raises(ActionController::RoutingError, path) do
        Rails.application.routes.recognize_path(path, method: :get)
      end
    end
  end
end
