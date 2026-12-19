require "test_helper"
require_relative "../../test_helpers/geolite_place_helper"

class Content::BuyTest < ActionDispatch::IntegrationTest
  include GeolitePlaceHelper

  test "the buy page opens on the default country for each language and gives every country a recommended and an alternative offer" do
    { en: "de", fr: "fr", de: "de", it: "it", es: "es", sv: "se", nl: "nl", pl: "pl" }.each do |locale, country|
      get Content::Page.find_by(base_slug: "buy", locale:).url_path

      assert_select "#where .country-tabs input[checked][value=?]", country
      css_select("#where .country-tabs input").each do |tab|
        assert_select "#where table.offers tbody[data-country=?]", tab["value"], count: 2
      end
    end
  end

  test "the buy page opens on the visitor's country when it has a tab, whatever the language" do
    with_geolite_place("DE") do
      get "/buy", headers: { "REMOTE_ADDR" => "203.0.113.8" }
      assert_select "#where .country-tabs input[checked]", count: 1
      assert_select "#where .country-tabs input[checked][value=de]"

      get "/fr/s-equiper", headers: { "REMOTE_ADDR" => "203.0.113.8" }
      assert_select "#where .country-tabs input[checked][value=de]"
    end

    with_geolite_place("NL") do
      get "/buy", headers: { "REMOTE_ADDR" => "203.0.113.8" }
      assert_select "#where .country-tabs input[checked][value=nl]"
    end
  end

  test "the buy page opens on the default country for a visitor from an unlisted country or an unknown address, and maps nearby countries and browser regions" do
    with_geolite_place("CH") do
      get "/buy", headers: { "REMOTE_ADDR" => "203.0.113.8", "Accept-Language" => "en-GB" }
      assert_select "#where .country-tabs input[checked][value=de]"

      get "/buy", headers: { "REMOTE_ADDR" => "10.0.0.8" }
      assert_select "#where .country-tabs input[checked][value=de]"

      get "/buy", headers: { "REMOTE_ADDR" => "10.0.0.8", "Accept-Language" => "en-GB,en;q=0.9" }
      assert_select "#where .country-tabs input[checked][value=gb]"

      get "/buy", headers: { "REMOTE_ADDR" => "10.0.0.8", "Accept-Language" => "en-US,en;q=0.9,nl-NL;q=0.8" }
      assert_select "#where .country-tabs input[checked][value=nl]"
    end

    with_geolite_place("PT") do
      get "/buy", headers: { "REMOTE_ADDR" => "203.0.113.8" }
      assert_select "#where .country-tabs input[checked][value=es]"
    end
  end

  test "the buy page's markdown, rendered with no visitor address, opens on the language's country" do
    with_geolite_place("DE") do
      markdown = Content::Page.find_by(base_slug: "buy", locale: :en).to_markdown

      assert_includes markdown, "Where to buy"
      assert_includes markdown, "£50"
    end
  end

  test "Bravo and the offers shipped from China stay outside the country tabs" do
    get "/buy"

    assert_select "#where table.offers:not(.offers--other) tbody:not([data-country]) th", text: /Bravo/
    assert_select "#from-china ~ .table-scroll tbody:not([data-country]) a[href^='https://www.lilygo.cc']", count: 2
  end
end
