require "test_helper"

class Content::PageTest < ActiveSupport::TestCase
  test "translated slugs keep the identity of their source page" do
    page = Content::Page.find("a-propos", locale: :fr)

    assert_equal "about", page.base_slug
    assert_equal "a-propos", page.to_param
    assert_equal "/fr/a-propos", page.url_path
    assert_equal "about", Content::Page.find_by(base_slug: page.base_slug, locale: :en).to_param
  end

  test "homepages retain their locale root URLs" do
    assert_equal "/", Content::Page.find("index", locale: :en).url_path
    assert_equal "/fr", Content::Page.find("index", locale: :fr).url_path
  end

  test "a page's Markdown lives at its address with .md, and a homepage's at index.md" do
    assert_equal "/index.md", Content::Page.find("index", locale: :en).markdown_path
    assert_equal "/fr/index.md", Content::Page.find("index", locale: :fr).markdown_path
    assert_equal "/fr/a-propos.md", Content::Page.find("a-propos", locale: :fr).markdown_path
    assert_equal "/easa/ads-l/nmea.md", Content::Page.find("easa/ads-l/nmea", locale: :en).markdown_path
  end

  test "a page is found at its address or at its Markdown's, with or without a trailing slash" do
    assert_equal "/fr/a-propos", Content::Page.at("/fr/a-propos/").url_path
    assert_equal "/fr/a-propos", Content::Page.at("/fr/a-propos.md").url_path
    assert_equal "/", Content::Page.at("").url_path
    assert_equal "/fr", Content::Page.at("/fr/index.md").url_path
    assert_equal "/articles", Content::Page.at("/blog").url_path
    assert_equal "/fr/articles/flotte-de-club", Content::Page.at("/fr/blog/flotte-de-club.md").url_path
    assert_nil Content::Page.at("/fr/about")
  end

  test "a reader in a language gets every page in it, and in English the pages not translated yet" do
    french = Content::Page.read_in(:fr)

    assert_equal Content::Page.read_in(:en).map(&:base_slug).sort, french.map(&:base_slug).sort
    assert_equal :fr, french.find { it.base_slug == "about" }.locale
    assert_equal :en, french.find { it.base_slug == "easa/ads-l/nmea" }.locale
  end

  test "nested pages retain their URL and source path" do
    page = Content::Page.find("easa/ads-l/nmea", locale: :en)

    assert_equal "/easa/ads-l/nmea", page.url_path
    assert_equal Rails.root.join("content/pages/easa/ads-l/nmea.html.erb"), page.path.expand_path
    assert_nil Content::Page.find_by(base_slug: page.base_slug, locale: :fr)
  end

  test "a locale never borrows another locale's URL slug" do
    assert_raises(Decant::FileNotFound) { Content::Page.find("about", locale: :fr) }
    assert_raises(Decant::FileNotFound) { Content::Page.find("a-propos", locale: :en) }
  end

  test "every page says when it last changed, and an article was published before that" do
    Content::Page.all.each do |page|
      assert_kind_of Date, page.updated_on, page.path
      assert_operator page.published_on, :<=, page.updated_on, page.path if page.article?
    end
  end

  test "a page with a publication date is an article, and a guide names its parent" do
    assert Content::Page.find("see-and-avoid", locale: :en).article?
    assert_not Content::Page.find("radar", locale: :en).article?

    guide = Content::Page.find("radar", locale: :fr)
    assert_equal "/fr/guides", guide.parent.url_path
    assert_nil Content::Page.find("guides", locale: :fr).parent
  end

  test "articles read oldest first, in their own language" do
    articles = Content::Page.find_by(base_slug: "articles/club-fleet", locale: :fr).reading_order

    assert_equal articles.map(&:published_on).sort, articles.map(&:published_on)
    assert_equal "articles/why-ads-l", articles.first.base_slug
    assert_equal [ :fr ], articles.map(&:locale).uniq
  end

  test "guides read in the order the guides index lists them" do
    radar = Content::Page.find("radar", locale: :en)

    assert_equal %w[mount go-first-steps bravo-first-steps pair-tango radar instruments displays controls power phone updates radio timing gps traffic], radar.reading_order.map(&:base_slug)
    assert_equal 5, radar.reading_position
    assert_equal "pair-tango", radar.previous_page.base_slug
    assert_equal "instruments", radar.next_page.base_slug
  end

  test "the first page of a section has nothing before it, and the last nothing after it" do
    assert_nil Content::Page.find("easa/ads-l/registry", locale: :en).previous_page
    assert_nil Content::Page.find("traffic", locale: :en).next_page
  end

  test "campaign landing pages marked noindex report noindex" do
    assert Content::Page.find("et-voila", locale: :en).noindex?
    assert_not Content::Page.find("ads-l", locale: :en).noindex?
  end

  test "content digests stay stable for a locale and differ across locales" do
    en = Content::Page.digest_for(:en)
    fr = Content::Page.digest_for(:fr)

    assert_match(/\A\h{64}\z/, en)
    assert_equal en, Content::Page.digest_for("en")
    assert_not_equal en, fr
  end
end
