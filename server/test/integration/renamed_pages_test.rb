require "test_helper"

class RenamedPagesTest < ActionDispatch::IntegrationTest
  test "the activation address the glass prints leads to the briefing app, from both languages" do
    get "/activate"
    assert_response :moved_permanently
    assert_redirected_to "/briefing/activate"

    get "/fr/activer"
    assert_response :moved_permanently
    assert_redirected_to "/briefing/activate"
  end

  test "the old update and settings pages lead to the briefing app, where the device is" do
    %w[/update /configure /manage /fr/mettre-a-jour /fr/regler /fr/mise-a-jour].each do |path|
      get path
      assert_redirected_to "/briefing", path
    end
  end

  test "the Go's old page address leads to its own, from both languages" do
    get "/features"
    assert_response :moved_permanently
    assert_redirected_to "/go"

    get "/fr/fonctionnalites"
    assert_redirected_to "/fr/go"
  end

  test "the old French buy address leads permanently to /fr/acheter" do
    get "/fr/s-equiper"
    assert_response :moved_permanently
    assert_redirected_to "/fr/acheter"
    follow_redirect!
    assert_response :success
  end

  test "simple-comme-bonjour, the address shared with French pilots, leads to the French two clicks page" do
    get "/simple-comme-bonjour"
    assert_response :moved_permanently
    assert_redirected_to "/fr/et-voila"
  end

  test "the old French briefing addresses lead to the same page, query kept" do
    get "/fr/briefing"
    assert_response :moved_permanently
    assert_redirected_to "/briefing"

    get "/fr/briefing/ownship?type=glider&rows=ff"
    assert_redirected_to "/briefing/ownship?type=glider&rows=ff"
  end

  test "an old French briefing address with doubled slashes stays on this site" do
    get "/fr//briefing"
    assert_redirected_to "http://www.example.com/briefing"

    get "/fr///briefing/console"
    assert_redirected_to "http://www.example.com/briefing/console"
  end

  test "the EASA ADS-L pages' old addresses lead to their place under /easa/ads-l" do
    get "/ads-l-registry"
    assert_response :moved_permanently
    assert_redirected_to "/easa/ads-l/registry"

    get "/ads-l-registry/nmea"
    assert_response :moved_permanently
    assert_redirected_to "/easa/ads-l/nmea"

    %w[registry callsign conformity nmea questions].each do |slug|
      get "/ads-l/#{slug}"
      assert_response :moved_permanently, slug
      assert_redirected_to "/easa/ads-l/#{slug}", slug
      follow_redirect!
      assert_response :success, slug
    end
  end

  test "the navigation apps page's old addresses under the comparison lead to its own, in every language" do
    get "/compare/apps"
    assert_response :moved_permanently
    assert_redirected_to "/navigation-apps"

    {
      "/fr/comparatif/applications" => "/fr/applications-de-navigation",
      "/de/vergleich/apps" => "/de/navigations-apps",
      "/es/comparativa/aplicaciones" => "/es/aplicaciones-de-navegacion",
      "/it/confronto/app" => "/it/app-di-navigazione"
    }.each do |old_path, new_path|
      get old_path
      assert_redirected_to new_path, old_path
      follow_redirect!
      assert_response :success, new_path
    end
  end
end
