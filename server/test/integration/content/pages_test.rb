require "test_helper"

class Content::PagesTest < ActionDispatch::IntegrationTest
  include PublishedPageAssertions

  I18n.available_locales.each do |locale|
    test "every #{locale} published page renders with its metadata, stylesheets, diagrams, pager, and no manifest" do
      pages = Content::Page.all.select { it.locale == locale }
      assert_not_empty pages

      pages.each do |page|
        get page.url_path

        assert_published_page_contract(page)
      end
    end
  end

  test "translated pages link to their translated and default canonical URLs" do
    get "/fr/a-propos", headers: { "Host" => "preview.example.com" }

    assert_response :success
    assert_select "link[rel=canonical][href=?]", "https://skyblip.eu/fr/a-propos"
    assert_select "link[rel=alternate][hreflang=en][href=?]", "https://skyblip.eu/about"
    assert_select "link[rel=alternate][hreflang=x-default][href=?]", "https://skyblip.eu/about"
    assert_select ".locale-switcher summary", text: "FR"
    assert_select ".locale-switcher a[href='/about'][hreflang=en]", text: "English"
  end

  test "the language switcher lists the browser's languages first, in its order, then the others by name" do
    get "/about", headers: { "Accept-Language" => "it-IT,es;q=0.5,fr;q=0.9,xx;q=0.8" }

    assert_equal %w[it fr es de en nl pl sv], css_select(".locale-switcher li").map { it["lang"] }
  end

  test "the footer offers the contact email first, then the repository on GitHub" do
    get "/fr/a-propos"

    assert_select ".site-footer-contact", text: /Écrivez-nous à contact@skyblip\.eu ou sur GitHub\./
    assert_select ".site-footer-contact a" do |links|
      assert_equal [ "mailto:contact@skyblip.eu", "https://github.com/fcatuhe/skyblip" ], links.map { it["href"] }
    end
  end

  test "untranslated content does not advertise a missing French alternate" do
    get "/easa/ads-l/nmea"

    assert_response :success
    assert_select "link[rel=alternate][hreflang=fr]", count: 0
    assert_select ".locale-switcher [aria-disabled=true]", text: "Français"
  end

  test "a locale the site does not speak, asked in the query, is ignored" do
    get "/about", params: { locale: "zz" }

    assert_response :success
    assert_select "html[lang=en]"
  end

  test "unknown and noncanonical content slugs are not recognized" do
    %w[/unknown /index /fr/index /fr/about /a-propos /fr/easa/ads-l/nmea /fr/fr /fr/fr/a-propos].each do |path|
      assert_raises(ActionController::RoutingError, path) do
        Rails.application.routes.recognize_path(path, method: :get)
      end
    end
  end

  test "the homepage takes no extension, so a scan for /.env gets a 404" do
    %w[/.env /.htpasswd /.json /.md /fr.env].each do |path|
      assert_raises(ActionController::RoutingError, path) do
        Rails.application.routes.recognize_path(path, method: :get)
      end
    end

    get "/index.md"

    assert_response :success
    assert_equal "text/markdown", response.media_type
  end

  test "an article offers its call to action before the next article and its sources" do
    get "/fr/articles/flotte-de-club"

    assert_select ".pager-place", text: "Tout comprendre · 5 sur 34"
    assert_select ".pager-link--previous[href='/fr/articles/reseau-ou-radio']", text: /Précédent/
    assert_select ".pager-link--next[href='/fr/articles/poche-ou-installe']", text: /Suivant/
    assert_equal %w[div nav], css_select(".cta-pair, nav.pager").map(&:name)

    get "/articles/who-sees-ads-l"

    assert_equal %w[div nav ul], css_select(".cta-pair, nav.pager, ul.sources").map(&:name)
  end

  test "old blog URLs redirect permanently to articles in every language and format" do
    I18n.available_locales.each do |locale|
      index = Content::Page.find_by(base_slug: "articles", locale:)
      article = Content::Page.find_by(base_slug: "articles/club-fleet", locale:)

      [ index.url_path, index.markdown_path, article.url_path, article.markdown_path ].each do |new_path|
        old_path = new_path.sub(%r{\A(/[^/]+)?/articles(?=/|\.md\z|\z)}, '\1/blog')
        get old_path

        assert_response :moved_permanently, old_path
        assert_redirected_to "http://www.example.com#{new_path}"
      end
    end

    {
      "/blog/who-sees-ads-l?utm_source=forum" => "/articles/who-sees-ads-l?utm_source=forum",
      "/blog/hello%20world" => "/articles/hello%20world",
      "/blog/caf%C3%A9" => "/articles/caf%C3%A9",
      "/blog/one%23two?ref=a" => "/articles/one%23two?ref=a"
    }.each do |old_path, new_path|
      get old_path

      assert_response :moved_permanently, old_path
      assert_redirected_to "http://www.example.com#{new_path}"
    end
  end

  test "the ADS-L and see-and-avoid pages follow the article layout in every language" do
    Content::Page.all.select { it.base_slug.in?(%w[ads-l see-and-avoid]) }.each do |page|
      get page.url_path

      articles_path = Content::Page.find_by(base_slug: "articles", locale: page.locale).url_path
      assert_select "main > section:first-child > .kicker a[href=?]", articles_path, 1, page.url_path
      assert_select "main > section:first-child > .lede", 1, page.url_path
      assert_select ".page-hero, .section-title", 0, page.url_path
      assert_select ".band--tint .cta-pair", 1, page.url_path
      assert_select "ul.sources ~ .band, section:has(.sources) ~ section", 0, page.url_path
    end
  end

  test "the ADS-L guide lists further articles as index cards and single references on their own line" do
    Content::Page.all.select { it.base_slug == "ads-l" }.each do |page|
      get page.url_path

      assert_select ".qa-grid .qa-card .tech-figure--card", 6, page.url_path
      assert_select ".tech-refs li > a.tech-ref:only-child", 6, page.url_path
    end
  end

  test "every articles index links to devices and the simulator from its hero" do
    Content::Page.all.select { it.base_slug == "articles" }.each do |articles|
      get articles.url_path

      buy_path = Content::Page.find_by(base_slug: "buy", locale: articles.locale).url_path
      try_path = Content::Page.find_by(base_slug: "skyblip-go", locale: articles.locale).url_path
      assert_select ".page-hero .signature a.button--primary[href=?]", buy_path, 1, articles.url_path
      assert_select ".page-hero .signature a[href=?]", try_path, 1, articles.url_path
    end
  end

  test "every card on the articles index shows a screen, a photo or a diagram from its page, in every language" do
    Content::Page.all.select { it.base_slug == "articles" }.each do |articles|
      get articles.url_path

      cards = css_select(".article-cards article")
      assert_operator cards.size, :>=, 18, articles.url_path
      cards.each do |card|
        assert card.at_css(".article-card-visual img, .article-card-visual svg"), "#{articles.url_path}: #{card.at_css("h3").text.squish}"
      end
    end

    get "/articles"
    assert_select ".article-cards .article-card-visual .tablet img[src*='sdvfr-next-traffic']"
  end

  test "a translated page's diagrams carry their English ids" do
    get "/fr/articles/sol-air"

    assert_select "figure#who-sees"
    assert_select "figure#radio-or-network"
  end

  test "application routes never resolve to the content controller" do
    %w[/briefing /briefing/login /fr/briefing /fr/briefing/console].each do |path|
      route = begin
        Rails.application.routes.recognize_path(path, method: :get)
      rescue ActionController::RoutingError
        nil
      end

      assert_not_equal "content/pages", route&.fetch(:controller), path
    end
  end

  test "a crawler gets no language redirect, a browser does" do
    get "/fr/a-propos", headers: { "User-Agent" => "Mozilla/5.0 AppleWebKit/537.36 (KHTML, like Gecko; compatible; Googlebot/2.1; +http://www.google.com/bot.html) Chrome/120.0.0.0 Safari/537.36" }
    assert_select ".locale-switcher:not([data-controller])"

    get "/fr/a-propos", headers: { "User-Agent" => "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36" }
    assert_select ".locale-switcher[data-controller=locale]"
  end

  test "every homepage hints the hero image as high priority" do
    Content::Page.all.select { it.base_slug == "index" }.each do |page|
      get page.url_path

      assert_select ".hero-figure img[fetchpriority=high]", 1, page.url_path
    end
  end

  test "top product pages and core ADS-L articles link to their localized ADS-L hub" do
    %w[
      index
      compare
      features
      skyblip-go
      articles/who-sees-ads-l
      articles/why-ads-l
      articles/adsl-interoperability
      articles/adsl-bands
      articles/adsl-only
      articles/adsl-status-2026-12
      articles/ground-to-air
    ].each do |base_slug|
      Content::Page.all.select { it.base_slug == base_slug }.each do |page|
        get page.url_path

        adsl_path = Content::Page.find_by(base_slug: "ads-l", locale: page.locale).url_path
        assert_select "main a[href=?]", adsl_path, { minimum: 1 }, page.url_path
      end
    end

    Content::Page.all.select { it.base_slug == "skyblip-go" }.each do |page|
      get page.url_path

      %w[compare navigation-apps].each do |target_slug|
        target_path = Content::Page.find_by(base_slug: target_slug, locale: page.locale).url_path
        assert_select "main a[href=?]", target_path, { minimum: 1 }, "#{page.url_path} -> #{target_path}"
      end
    end
  end

  test "navigation apps and comparison pages link to their localized skyBlip Bravo page" do
    %w[navigation-apps compare].each do |base_slug|
      Content::Page.all.select { it.base_slug == base_slug }.each do |page|
        get page.url_path

        bravo_path = Content::Page.find_by(base_slug: "skyblip-bravo", locale: page.locale).url_path
        assert_select "main a[href=?]", bravo_path, { minimum: 1 }, "#{page.url_path} -> #{bravo_path}"
      end
    end
  end

  test "navigation apps and Bravo pages link to their localized SkyDemon receiver article" do
    %w[navigation-apps skyblip-bravo].each do |base_slug|
      Content::Page.all.select { it.base_slug == base_slug }.each do |page|
        get page.url_path

        article_path = Content::Page.find_by(base_slug: "articles/skydemon-traffic-receiver", locale: page.locale).url_path
        assert_select "main a[href=?]", article_path, { minimum: 1 }, "#{page.url_path} -> #{article_path}"
      end
    end
  end

  test "ADS-L hubs link to their localized non-certified conspicuity and PowerFLARM Flex articles" do
    Content::Page.all.select { it.base_slug == "ads-l" }.each do |page|
      get page.url_path

      %w[articles/non-certified-e-conspicuity articles/powerflarm-flex-or-adsl].each do |target_slug|
        target_path = Content::Page.find_by(base_slug: target_slug, locale: page.locale).url_path
        assert_select "main a[href=?]", target_path, { minimum: 1 }, "#{page.url_path} -> #{target_path}"
      end
    end
  end

  test "Bravo pages link to their localized DF17, DF18 and Mode S article" do
    Content::Page.all.select { it.base_slug == "skyblip-bravo" }.each do |page|
      get page.url_path

      article_path = Content::Page.find_by(base_slug: "articles/df17-df18-mode-s", locale: page.locale).url_path
      assert_select "main a[href=?]", article_path, { minimum: 1 }, "#{page.url_path} -> #{article_path}"
    end
  end

  test "network-or-radio articles link to their localized failure-modes synthesis article" do
    Content::Page.all.select { it.base_slug == "articles/network-or-radio" }.each do |page|
      get page.url_path

      article_path = Content::Page.find_by(base_slug: "articles/failure-modes-air-and-ground", locale: page.locale).url_path
      assert_select "main a[href=?]", article_path, { minimum: 1 }, "#{page.url_path} -> #{article_path}"
    end
  end
end
