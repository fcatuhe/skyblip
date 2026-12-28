require "test_helper"

class Content::JourneyTest < ActionDispatch::IntegrationTest
  test "the site menu and footer lead to the same stages in both languages" do
    { "/fr" => [ %w[/fr/go /fr/essayer /fr/articles /fr/acheter /fr/guides], [ "Appareils", "Essayer", "Tout comprendre", "Acheter", "Guides" ], "/fr/installer" ],
      "/" => [ %w[/go /try /articles /buy /guides], [ "Devices", "Try it", "Explained", "Buy", "Guides" ], "/install" ] }.each do |path, (stages, labels, install_path)|
      get path

      links = css_select(".site-nav > .site-nav-links a")
      assert_equal stages, links.map { |link| link["href"] }
      assert_equal labels, links.map(&:text)

      drawer_primary = css_select(".site-nav-panel .site-nav-links:not(.site-nav-links--owners) a")
      assert_equal stages, drawer_primary.map { |link| link["href"] }
      assert_equal labels, drawer_primary.map(&:text)

      assert_select ".site-nav-panel .site-nav-links--owners a[href=?]", install_path
      assert_select ".site-nav-panel .site-nav-links--owners a[href=?]", briefing_root_path

      footer_hrefs = css_select(".site-footer-columns a").map { |link| link["href"] }
      assert_empty stages - footer_hrefs
    end
  end

  test "a guide, install, and an article keep their index selected in the site menu" do
    { "/fr/radar" => "/fr/guides", "/radar" => "/guides", "/fr/installer" => "/fr/guides", "/install" => "/guides", "/fr/articles/poche-ou-installe" => "/fr/articles", "/articles/pocket-or-installed" => "/articles" }.each do |path, index|
      get path

      assert_select ".site-nav > .site-nav-links a[aria-current]", count: 1
      assert_select ".site-nav > .site-nav-links a[aria-current=true][href=?]", index
    end
  end

  test "each device page links to all three devices in the sticky header, selects itself and keeps Devices selected" do
    [ "", "/fr" ].each do |prefix|
      paths = %w[go bravo tango].map { |device| "#{prefix}/#{device}" }
      paths.each do |path|
        get path

        assert_equal paths, css_select(".device-tabs a").map { |link| link["href"] }
        assert_select ".device-tabs a[aria-current=page]", count: 1
        assert_select ".device-tabs a[aria-current=page][href=?]", path
        assert_select ".site-header > .site-nav + .device-tabs"
        assert_select ".site-nav > .site-nav-links a[aria-current]", count: 1
        assert_select ".site-nav > .site-nav-links a[aria-current][href=?]", paths.first
        buy_href = "#{prefix.empty? ? '/buy' : '/fr/acheter'}#where"
        try_href = prefix.empty? ? "/try" : "/fr/essayer"
        assert_select ".page-hero .signature a.button--primary[href=?]", buy_href, count: 1
        assert_select ".page-hero .signature a[href=?]", try_href, count: 1
      end
    end
  end

  test "the home simulator loads lazily after the radar explanation and links to the dedicated simulator" do
    { "/fr" => "/fr/essayer", "/" => "/try" }.each do |home, trial|
      get home

      assert_select "#where-to-look + #simulator turbo-frame#simulator_build[loading=lazy][src=?]",
        briefing_simulator_build_path(locale: home == "/fr" ? "fr" : "en")
      assert_select "#simulator a[href=?]", trial

      get trial
      assert_select "#simulator turbo-frame#simulator_build[loading=eager]"
    end
  end

  test "the localized installation pages lead to Briefing and keep the manual instructions addressable" do
    { "/fr/installer" => [ "fr", "/install" ], "/install" => [ "en", "/fr/installer" ] }.each do |path, (locale, translation)|
      get path

      assert_response :success
      assert_select "link[rel=alternate][href=?]", Content.canonical_url(translation)
      assert_select "main a[href=?]", briefing_setup_path(locale:)
      assert_no_match "CURRENT.UF2", response.body
      assert_select "#si-quelque-chose-bloque a[href=?]", briefing_activation_path(locale:)
      assert_select "#si-quelque-chose-bloque #transponder"

      get briefing_setup_path(locale:)
      assert_select "[data-panel=unsupported] a[href=?]", "#{path}#si-quelque-chose-bloque"
    end
  end

  test "old product and purchase links still land at their sections" do
    [ "", "/fr" ].each do |prefix|
      get "#{prefix}/#{prefix.empty? ? 'buy' : 'acheter'}"
      assert_select "#where, #compare, #install, #install-bravo, #type", count: 5
      assert_select "#install a[href=?]", prefix.empty? ? "/install" : "/fr/installer"

      get "#{prefix}/bravo"
      assert_select "#status, #install, #buy", count: 3

      get "#{prefix}/tango"
      assert_select "#buy"

      get "#{prefix}/go"
      assert_select "a#controls[href=?]", prefix.empty? ? "/controls#two-contacts" : "/fr/commandes#two-contacts"
      assert_select "a#power[href=?]", prefix.empty? ? "/power" : "/fr/alimentation"

      get prefix.empty? ? "/roadmap" : "/fr/a-venir"
      assert_select "a#bravo[href=?]", "#{prefix}/bravo"
      assert_select "a#tango[href=?]", "#{prefix}/tango"
    end
  end
end
