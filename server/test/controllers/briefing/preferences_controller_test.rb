require "test_helper"

class Briefing::PreferencesControllerTest < ActionDispatch::IntegrationTest
  test "the settings switch the language with the site's switcher, every language at the same address" do
    get briefing_preferences_path

    assert_response :success
    assert_select ".preferences-language .locale-switcher[data-controller=locale] summary", text: "EN"
    assert_select ".locale-switcher [aria-current=true]", text: "English"
    assert_select ".locale-switcher a[href='/briefing/preferences'][hreflang=fr][data-locale-locale-param=fr]", text: "Français"
    assert_select "main script, main style, main [style], main [onclick]", count: 0
  end

  test "before any choice the app speaks the browser's language, and a choice wins over it" do
    get briefing_root_path, headers: { "Accept-Language" => "nl-NL,fr-FR;q=0.8,en;q=0.5" }
    assert_select "html[lang=fr]"

    cookies[:locale] = "en"
    get briefing_root_path, headers: { "Accept-Language" => "fr-FR" }
    assert_select "html[lang=en]"
  end

  test "the simulator a French public page embeds speaks French" do
    get "/fr/essayer"
    frame = css_select("turbo-frame#simulator_build").first
    assert_equal briefing_simulator_build_path(locale: :fr), frame["src"]

    VCR.use_cassette("github/releases") { get frame["src"] }
    assert_select "html[lang=fr]"
  end
end
