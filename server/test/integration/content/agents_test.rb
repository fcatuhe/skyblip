require "test_helper"

class Content::AgentsTest < ActionDispatch::IntegrationTest
  I18n.available_locales.each do |locale|
    test "every #{locale} page answers in Markdown at its .md address, naming its HTML as canonical" do
      pages = Content::Page.all.select { it.locale == locale }
      assert_not_empty pages

      pages.each do |page|
        get page.markdown_path

        assert_response :success, page.markdown_path
        assert_equal "text/markdown", response.media_type
        assert_match(/^# \S/, response.body, page.markdown_path)
        assert_equal %(<#{Content.canonical_url(page.url_path)}>; rel="canonical", <#{page.url_path}>; rel="alternate"; type="text/html"), response.headers["Link"]
      end
    end
  end

  test "a page's HTML points at its Markdown in the head and in a Link header" do
    get "/fr/a-propos"

    assert_select "link[rel=alternate][type='text/markdown'][href=?]", "https://skyblip.eu/fr/a-propos.md"
    assert_includes response.headers["Link"], %(</fr/a-propos.md>; rel="alternate"; type="text/markdown")
    assert_includes response.headers["Vary"], "Accept"
  end

  test "the same address answers in Markdown to a client that asks for it, and in HTML to a browser" do
    get "/radar", headers: { "Accept" => "text/markdown, text/html, */*" }
    assert_equal "text/markdown", response.media_type
    assert_includes response.headers["Vary"], "Accept"

    get "/", headers: { "Accept" => "text/markdown" }
    assert_equal "text/markdown", response.media_type

    get "/radar", headers: { "Accept" => "text/html,application/xhtml+xml,*/*;q=0.8" }
    assert_equal "text/html", response.media_type

    get "/radar", headers: { "Accept" => "image/png" }
    assert_response :not_acceptable
  end

  test "a Markdown request for no page answers in Markdown and points at its language's llms.txt" do
    [ [ "/nope.md", {}, "/llms.txt" ], [ "/fr/about.md", {}, "/fr/llms.txt" ], [ "/nope", { "Accept" => "text/markdown" }, "/llms.txt" ] ].each do |path, headers, llms|
      get path, headers: headers

      assert_response :not_found, path
      assert_equal "text/markdown", response.media_type
      assert_includes response.body, "(https://skyblip.eu#{llms})"
    end

    get "/nope"
    assert_response :not_found
    assert_equal "text/html", response.media_type
  end

  test "llms.txt links the Markdown of pages that exist, and every page links llms.txt" do
    get "/llms.txt"

    assert_response :success
    assert_equal "noindex", response.headers["X-Robots-Tag"]
    assert response.body.start_with?("# skyBlip\n")
    links = response.body.scan(%r{\(https://skyblip\.eu(/[^)]*\.md)\)}).flatten
    assert_operator links.size, :>=, 30
    assert_equal links.sort, (Content::Page.all.map(&:markdown_path) & links).sort
    assert_includes links, "/navigation-apps.md"

    get "/radar"
    assert_select "footer a[href='/llms.txt']"
  end

  test "each language has its llms.txt, which lists the pages not translated yet in English and names the MCP server" do
    get "/fr/llms.txt"

    assert_response :success
    assert_equal "noindex", response.headers["X-Robots-Tag"]
    assert_includes response.body, "(https://skyblip.eu/fr/a-propos.md)"
    assert_includes response.body, "(https://skyblip.eu/easa/ads-l/nmea.md)"
    assert_includes response.body, "(https://skyblip.eu/fr/ads-l.md)"
    assert_includes response.body, "(https://skyblip.eu/fr/applications-de-navigation.md)"
    assert_includes response.body, "(https://skyblip.eu/fr/llms-full.txt)"
    assert_includes response.body, "https://skyblip.eu/mcp,"
    assert_includes response.body, "- [English](https://skyblip.eu/llms.txt)"

    get "/fr/a-propos"
    assert_select "footer a[href='/fr/llms.txt']"
  end

  test "each language's llms-full.txt holds its own pages" do
    get "/fr/llms-full.txt"

    assert_equal "noindex", response.headers["X-Robots-Tag"]
    assert_includes response.body, "Source: https://skyblip.eu/fr/a-propos\n"
    assert_includes response.body, "Source: https://skyblip.eu/easa/ads-l/nmea\n"
    assert_not_includes response.body, "Source: https://skyblip.eu/about\n"
  end

  test "each language has an Atom feed of its pages, latest change first, that every page links" do
    get "/fr/feed.atom"

    assert_response :success
    assert_equal "application/atom+xml", response.media_type
    feed = Nokogiri::XML(response.body).remove_namespaces!
    updated = feed.xpath("//entry/updated").map(&:text)
    assert_equal Content::Page.read_in(:fr).size, updated.size
    assert_equal updated.sort.reverse, updated
    assert_equal "https://skyblip.eu/fr/a-propos.md", feed.at_xpath("//entry[id='https://skyblip.eu/fr/a-propos']/link[@type='text/markdown']/@href").text
    assert_equal "https://skyblip.eu/fr/articles/flotte-de-club", feed.at_xpath("//entry[id='https://skyblip.eu/fr/blog/flotte-de-club']/link[@type='text/html']/@href").text
    assert_equal "https://skyblip.eu/fr/articles/flotte-de-club.md", feed.at_xpath("//entry[id='https://skyblip.eu/fr/blog/flotte-de-club']/link[@type='text/markdown']/@href").text
    assert_equal "https://skyblip.eu/fr/articles", feed.at_xpath("//entry[id='https://skyblip.eu/fr/blog']/link[@type='text/html']/@href").text

    get "/fr/a-propos"
    assert_select "link[rel=alternate][type='application/atom+xml'][href=?]", "https://skyblip.eu/fr/feed.atom"
  end

  test "llms-full.txt holds every English page but the legal notice" do
    get "/llms-full.txt"

    assert_response :success
    assert_equal "noindex", response.headers["X-Robots-Tag"]
    assert_includes response.body, "Source: https://skyblip.eu/radar\n\n[Guides](https://skyblip.eu/guides.md)\n\n# Read the radar, alarm and nearby traffic list."
    assert_includes response.body, "Source: https://skyblip.eu/easa/ads-l/nmea\n"
    assert_not_includes response.body, "Source: https://skyblip.eu/legal-notice"
    assert_not_includes response.body, "Source: https://skyblip.eu/fr"
  end

  test "llms-full.txt keeps its fragment cache across deploy revisions and answers 304 to a matching ETag" do
    was_caching = ActionController::Base.perform_caching
    was_revision = Rails.configuration.x.revision
    writes = 0
    subscriber = ActiveSupport::Notifications.subscribe("write_fragment.action_controller") { writes += 1 }

    ActionController::Base.perform_caching = true
    Rails.configuration.x.revision = "rev-before"
    get "/llms-full.txt"

    assert_response :success
    etag = response.headers["ETag"]
    assert_predicate etag, :present?
    assert_equal 1, writes

    Rails.configuration.x.revision = "rev-after"
    get "/llms-full.txt"

    assert_response :success
    assert_equal etag, response.headers["ETag"]
    assert_equal 1, writes

    get "/llms-full.txt", headers: { "If-None-Match" => etag }

    assert_response :not_modified
    assert_equal "noindex", response.headers["X-Robots-Tag"]
  ensure
    ActiveSupport::Notifications.unsubscribe(subscriber) if subscriber
    ActionController::Base.perform_caching = was_caching
    Rails.configuration.x.revision = was_revision
  end

  test "a publicly cached llms-full.txt sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    get "/llms-full.txt",
      headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end
end
