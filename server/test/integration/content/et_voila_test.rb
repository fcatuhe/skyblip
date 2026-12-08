require "test_helper"
require_relative "../../test_helpers/geolite_place_helper"

class Content::EtVoilaTest < ActionDispatch::IntegrationTest
  include GeolitePlaceHelper

  test "the two clicks page gives every country tab one buy button, and one install button" do
    { "/et-voila" => "gb", "/fr/simple-comme-bonjour" => "fr" }.each do |path, country|
      get path

      assert_select ".click .country-tabs input[checked][value=?]", country
      css_select(".click .country-tabs input").each do |tab|
        assert_select ".click a.button[data-country=?][rel=sponsored]", tab["value"], count: 1
      end
      assert_select ".click a.button[href^=?]", briefing_setup_path, count: 1
    end
  end

  test "the two clicks page opens on the visitor's country, with the country names kept for screen readers" do
    with_geolite_place("DE") do
      get "/fr/simple-comme-bonjour", headers: { "REMOTE_ADDR" => "203.0.113.8" }

      assert_select ".click .country-tabs input[checked][value=de]"
      assert_select ".click .country-tabs label[title=Allemagne] .visually-hidden", text: "Allemagne"
    end
  end
end
