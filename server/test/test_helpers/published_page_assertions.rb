module PublishedPageAssertions
  PAGE_STYLESHEET_AREAS = { "index" => %w[simulator], "skyblip-go" => %w[simulator] }
  GENERIC_LINK_TEXTS = [ "click here", "click this", "go", "here", "this", "start", "right here", "more", "learn more" ].freeze

  def assert_published_page_contract(page)
    assert_response :success, page.url_path
    assert_equal "content/pages", request.path_parameters[:controller]
    assert_select "html[lang=?]", page.locale.to_s
    assert_select "link[rel=canonical][href=?]", Content.canonical_url(page.url_path)
    assert_select "link[rel=ard][href=?]", "https://skyblip.eu/.well-known/ard.json"
    assert_select "link[rel=manifest]", { count: 0 }, page.path

    assert_published_page_metadata(page)
    assert_published_page_stylesheets(page)
    assert_published_page_pager(page) if page.parent
    assert_published_page_diagrams(page)
    assert_published_page_images(page)
    assert_published_page_links(page)
  end

  def assert_published_page_metadata(page)
    title = css_select("head > title").text
    assert_operator title.length, :<=, 60, page.path
    assert_includes title, "skyBlip", page.path
    h1 = css_select("h1").first&.text&.squish
    assert_not_equal title.downcase, h1.downcase, page.path if h1.present? && !page.noindex?
    assert_match(/\A(?:skyBlip|¿?(?:\p{Lu}|\d))/, title, page.path)
    assert_no_match(/\AskyBlip[\s\u00a0]*:\s*\p{Ll}/, title, page.path)
    assert_operator css_select("meta[name=description]").first["content"].length, :<=, 155, page.path
    assert_select "meta[property='og:image'][content^='https://skyblip.eu/assets/share/']", 1, page.path
    assert_select "meta[property='og:image:width'][content='1200']"
    assert_select "meta[name='twitter:card'][content=summary_large_image]"
    assert_includes structured_data_types, "WebPage", page.path
  end

  def assert_published_page_stylesheets(page)
    assert_equal PAGE_STYLESHEET_AREAS.fetch(page.base_slug, []), linked_areas, page.path
    assert_includes stylesheets, "_global.css", page.path
  end

  def assert_published_page_pager(page)
    assert_equal 1, css_select("nav.pager").size, page.url_path
    assert_equal [ page.previous_page&.url_path ].compact, css_select("nav.pager a[rel=prev]").map { it["href"] }, page.url_path
    assert_equal [ page.next_page&.url_path ].compact, css_select("nav.pager a[rel=next]").map { it["href"] }, page.url_path
  end

  def assert_published_page_diagrams(page)
    css_select("figure:has(svg[role=img])").each do |figure|
      assert figure["id"].present?, "#{page.url_path}: #{figure["class"]}"
      assert_equal 1, css_select("[id='#{figure["id"]}']").size, "#{page.url_path}##{figure["id"]}"
    end
  end

  def assert_published_page_images(page)
    css_select("img").each do |image|
      assert image["width"].present? && image["height"].present?, "#{page.url_path}: #{image.to_html}"
      assert image.key?("alt"), "#{page.url_path}: #{image.to_html}"
    end
    css_select("figure img").each do |image|
      next if image.ancestors(".article-card-visual").any?
      assert image["alt"].present?, "#{page.url_path}: #{image.to_html}"
    end
  end

  def assert_published_page_links(page)
    css_select("a[href]").each do |link|
      text = link.text.squish.downcase
      assert_not_includes GENERIC_LINK_TEXTS, text, "#{page.url_path}: #{link.to_html}"
    end
    assert_outbound_links_open_in_new_tab(page.url_path)
  end

  def assert_outbound_links_open_in_new_tab(context = request.fullpath)
    outbound = css_select("a[href]").select { Content.outbound_url?(it["href"]) }
    outbound.each do |link|
      assert_equal "_blank", link["target"], "#{context}: #{link.to_html}"
      assert_not_includes link["rel"].to_s.split, "noopener", "#{context}: #{link.to_html}"
      assert_not_includes link["rel"].to_s.split, "opener", "#{context}: #{link.to_html}"
    end
    outbound
  end

  def stylesheets
    css_select("link[rel=stylesheet]").map { |link| link["href"].delete_prefix("/assets/").sub(/-\h{8}\.css\z/, ".css") }
  end

  def linked_areas
    stylesheets.map { |path| File.dirname(path) }.uniq.without(".")
  end

  def structured_data_graph
    JSON.parse(css_select("script[type='application/ld+json']").first.text).fetch("@graph")
  end

  def structured_data_types = structured_data_graph.pluck("@type")

  def structured_data(type) = structured_data_graph.find { |node| node["@type"] == type }
end
