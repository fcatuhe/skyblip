require "test_helper"
require "tmpdir"
require "zlib"

class Content::SitemapTest < ActiveSupport::TestCase
  test "the sitemap lists indexable content with translated, nested, and hreflang URLs" do
    sitemap = Content::Sitemap.new
    document = Nokogiri::XML(sitemap.to_xml)
    urls = document.xpath("//xmlns:loc").map(&:text)
    indexable = Content::Page.all.reject(&:noindex?)

    assert_equal indexable.map { |page| Content.canonical_url(page.url_path) }.sort, urls
    assert_includes urls, "https://skyblip.eu/fr/a-propos"
    assert_includes urls, "https://skyblip.eu/easa/ads-l/nmea"
    assert_includes urls, "https://skyblip.eu/fr/ads-l"
    assert urls.none? { |url| url.include?("/et-voila") }
    assert urls.none? { |url| url.include?("/briefing") }
    assert_empty document.xpath("//xmlns:changefreq | //xmlns:priority")

    ads_l_entry = document.xpath("//xmlns:url").find { |url| url.at_xpath("xmlns:loc").text == "https://skyblip.eu/ads-l" }
    alternates = ads_l_entry.xpath("xhtml:link", "xhtml" => "http://www.w3.org/1999/xhtml").to_h { |link| [ link["hreflang"], link["href"] ] }
    assert_equal({
      "en" => "https://skyblip.eu/ads-l",
      "fr" => "https://skyblip.eu/fr/ads-l",
      "de" => "https://skyblip.eu/de/ads-l",
      "it" => "https://skyblip.eu/it/ads-l",
      "es" => "https://skyblip.eu/es/ads-l",
      "sv" => "https://skyblip.eu/sv/ads-l",
      "nl" => "https://skyblip.eu/nl/ads-l",
      "pl" => "https://skyblip.eu/pl/ads-l",
      "x-default" => "https://skyblip.eu/ads-l"
    }, alternates)
  end

  test "each entry carries the date its page says it last changed" do
    document = Nokogiri::XML(Content::Sitemap.new.to_xml)
    page = Content::Page.find("radar", locale: :fr)
    entry = document.xpath("//xmlns:url").find { |url| url.at_xpath("xmlns:loc").text == "https://skyblip.eu/fr/radar" }

    assert_equal page.updated_on.iso8601, entry.at_xpath("xmlns:lastmod").text
    assert_equal Content::Page.all.reject(&:noindex?).size, document.xpath("//xmlns:lastmod").size
  end

  test "entry URLs use translated slugs" do
    page = Content::Page.find("a-propos", locale: :fr)
    entry = Content::Sitemap::Entry.new(page)

    assert_equal "https://skyblip.eu/fr/a-propos", entry.canonical_url
  end

  test "sitemap output stays current when checkout timestamps change" do
    page = Content::Page.find("a-propos", locale: :fr)
    source_stat = page.path.stat

    begin
      Dir.mktmpdir do |directory|
        sitemap = Content::Sitemap.new(build_dir: directory, generate_robots: true)
        File.utime(Time.utc(2000, 1, 1), Time.utc(2000, 1, 1), page.path)
        sitemap.generate
        original_xml = sitemap.to_xml
        original_gzip = File.binread(File.join(directory, "sitemap.xml.gz"))

        File.utime(Time.utc(2001, 1, 1), Time.utc(2001, 1, 1), page.path)

        assert_equal original_xml, sitemap.to_xml
        assert sitemap.current?
        sitemap.generate
        assert_equal original_gzip, File.binread(File.join(directory, "sitemap.xml.gz"))
      end
    ensure
      File.utime(source_stat.atime, source_stat.mtime, page.path)
    end
  end

  test "generation writes matching XML gzip and robots files and detects outdated output" do
    Dir.mktmpdir do |directory|
      sitemap = Content::Sitemap.new(build_dir: directory, generate_robots: true)

      assert_not sitemap.current?
      assert_equal Content::Page.all.reject(&:noindex?).size, sitemap.generate
      assert sitemap.current?
      assert_equal sitemap.to_xml, Zlib::GzipReader.open(File.join(directory, "sitemap.xml.gz"), &:read)
      robots = File.read(File.join(directory, "robots.txt"))
      assert_includes robots, "Sitemap: https://skyblip.eu/sitemap.xml\n"
      assert_not_includes robots, "sitemap.xml.gz"
      assert_includes robots, "User-agent: *\nContent-Signal: search=yes, ai-input=yes, ai-train=yes\nAllow: /\nDisallow: /presentations\nDisallow: /fr/presentations\n"

      File.write(File.join(directory, "sitemap.xml"), "outdated")

      assert_not sitemap.current?
    end
  end

  test "invalid sitemap configuration fails before writing output" do
    sitemap = Content::Sitemap.new(base_url: "not a URL")

    assert_raises(ActiveModel::ValidationError) { sitemap.generate }
  end
end
