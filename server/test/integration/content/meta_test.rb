require "test_helper"

class Content::MetaTest < ActionDispatch::IntegrationTest
  include PublishedPageAssertions

  test "a public page fits its title and description in a search result and shares a 1200x630 image" do
    page = Content::Page.find("about", locale: :en)
    get page.url_path

    assert_published_page_metadata(page)
  end

  test "a page shares the card it names" do
    get "/fr/bravo"
    assert_select "meta[property='og:image'][content*='/share/bravo-']"
    assert_select "meta[property='og:locale'][content=fr_FR]"
    assert_select "meta[property='og:locale:alternate'][content=en_GB]"

    get "/radar"
    assert_select "meta[property='og:image'][content*='/share/radar-']"

    get "/easa/ads-l/nmea"
    assert_select "meta[property='og:image'][content*='/share/go-']"
    assert_select "meta[property='og:locale:alternate']", 0
  end

  test "the homepage describes the organization and the site" do
    get "/fr"

    assert_equal "Trafic ADS-L et FLARM, dès 68 € · skyBlip", css_select("head > title").text
    assert_equal "https://github.com/fcatuhe/skyblip", structured_data("Organization")["sameAs"].first
    assert_equal %w[en fr de it es sv nl pl], structured_data("WebSite")["inLanguage"]
  end

  test "a guide carries its breadcrumb through the guides index" do
    get "/fr/radar"

    crumbs = structured_data("BreadcrumbList")["itemListElement"]
    assert_equal [ "https://skyblip.eu/fr", "https://skyblip.eu/fr/guides", "https://skyblip.eu/fr/radar" ], crumbs.pluck("item")
    assert_equal [ 1, 2, 3 ], crumbs.pluck("position")
  end

  test "the Go and Bravo are marked up as products, with the lowest price each page shows" do
    get "/go"
    offer = structured_data("Product")["offers"]
    assert_equal [ "AggregateOffer", "68", "EUR" ], offer.values_at("@type", "lowPrice", "priceCurrency")
    assert_equal "https://skyblip.eu/buy", offer["url"]

    get "/bravo"
    offer = structured_data("Product")["offers"]
    assert_equal [ "AggregateOffer", "52.15", "EUR" ], offer.values_at("@type", "lowPrice", "priceCurrency")

    %w[/tango /buy /].each do |path|
      get path
      assert_not_includes structured_data_types, "Product", path
    end

    get "/buy"
    items = structured_data("ItemList")["itemListElement"]
    assert_equal [ 1, 2 ], items.pluck("position")
    assert_equal [ "skyBlip Go", "skyBlip Bravo" ], items.map { it.dig("item", "name") }
    assert_equal [ "68", "52.15" ], items.map { it.dig("item", "offers", "lowPrice") }
    assert_equal [ "https://skyblip.eu/go", "https://skyblip.eu/bravo" ], items.map { it.dig("item", "url") }
    assert_equal [ "https://skyblip.eu/buy", "https://skyblip.eu/buy" ], items.map { it.dig("item", "offers", "url") }

    get "/de/kaufen"
    items = structured_data("ItemList")["itemListElement"]
    assert_equal [ "https://skyblip.eu/de/go", "https://skyblip.eu/de/bravo" ], items.map { it.dig("item", "url") }
    assert_equal [ "https://skyblip.eu/de/kaufen", "https://skyblip.eu/de/kaufen" ], items.map { it.dig("item", "offers", "url") }
  end

  test "the questions a page answers are marked up as an FAQ, and a page without them has none" do
    get "/go"
    question = structured_data("FAQPage")["mainEntity"].first
    assert_equal [ "Question", "Does Go transmit FLARM?" ], question.values_at("@type", "name")
    assert_match(/\ANo\. Go receives FLARM, so gliders/, question.dig("acceptedAnswer", "text"))

    get "/mount"
    assert_not_includes structured_data_types, "FAQPage"
  end

  test "a long-form page is an article with its publication date" do
    get "/see-and-avoid"

    article = structured_data("Article")
    assert_equal [ "2026-09-23", "François Catuhe" ], [ article["datePublished"], article.dig("author", "name") ]
    assert_select "meta[property='og:type'][content=article]"
  end

  test "an application page takes the title its view gives and no structured data" do
    get "/briefing"

    assert_equal "Briefing · skyBlip", css_select("head > title").text
    assert_select "script[type='application/ld+json']", 0
  end

  test "the multilingual ADS-L guide carries hreflang alternates and FAQ structured data" do
    get "/de/ads-l"

    assert_response :success
    assert_select "link[rel=alternate][hreflang=en][href='https://skyblip.eu/ads-l']"
    assert_select "link[rel=alternate][hreflang=fr][href='https://skyblip.eu/fr/ads-l']"
    assert_select "link[rel=alternate][hreflang=x-default][href='https://skyblip.eu/ads-l']"
    assert_includes structured_data_types, "FAQPage"
  end
end
