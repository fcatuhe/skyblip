module PagesHelper
  DEVICE_PAGES = %w[features skyblip-bravo skyblip-tango].freeze
  PHONE_TABLE_CHARACTERS = 60
  STORES = {
    "link.amazon" => "Amazon",
    "www.seeedstudio.com" => "Seeed Studio",
    "www.lilygo.cc" => "LilyGO",
    "s.click.aliexpress.com" => "AliExpress"
  }.freeze
  NEARBY_STORE_COUNTRIES = {
    "ad" => "es",
    "at" => "de",
    "li" => "de",
    "lu" => "fr",
    "mc" => "fr",
    "pt" => "es",
    "sm" => "it",
    "va" => "it"
  }.freeze

  def link_to_page(slug, label: nil, label_type: :title, anchor: nil, **html_options)
    page = find_page(slug)
    label ||= label_type == :nav ? page.nav_label : page.title

    lang = page.locale unless page.locale == I18n.locale
    link_to label, page_url_for(page, only_path: true, anchor:), { lang: }.merge(html_options)
  end

  def tech_ref_link(slug, label: nil)
    page = find_page(slug)
    text = label || page.display_question
    lang = page.locale unless page.locale == I18n.locale

    link_to page_url_for(page, only_path: true), class: "tech-ref", lang: do
      safe_join [ render("shared/tech_icon"), text ]
    end
  end

  def stack_wide_tables(html)
    html.gsub(%r{<table\b.*?</table>}m) { stack_table(it) }.html_safe
  end

  def open_outbound_links(html)
    html.gsub(/<a\b[^>]*>/i) { open_outbound_link(it) }.html_safe
  end

  def tech_meta(page, include_date: false)
    parts = [ t("sheets.minutes", count: page.reading_minutes) ]
    parts << t("sheets.sources", count: page.sources_count) if page.sources_count.positive?
    parts << t("sheets.updated", date: l(page.updated_on, format: :short_date)) if include_date
    parts.join(" · ")
  end

  def locale_article_count
    Content::Page.all.count { it.locale == I18n.locale && it.frontmatter[:parent] == "articles" }
  end

  def changelog_path_for(locale = I18n.locale)
    Content::Changelog.path_for(locale)
  end

  def device_tab_link(slug)
    page = find_page(slug)
    short = page.nav_label.delete_prefix("skyBlip ")
    label = safe_join([ tag.span("skyBlip ", class: "visually-hidden"), short ])

    link_to_page slug, label:, "aria-current": ("page" if on_page?(slug))
  end

  def legal_notice(field) = Rails.application.credentials.dig(:legal, field)

  def on_page?(slug)
    @page&.base_slug == slug
  end

  def nav_current(slug)
    if on_page?(slug)
      "page"
    elsif slug == DEVICE_PAGES.first && DEVICE_PAGES.include?(@page&.base_slug)
      "true"
    elsif slug == "guides" && @page&.base_slug == "install"
      "true"
    elsif @page&.parent&.base_slug == slug
      "true"
    end
  end

  def pages_image_tag(path, options = {})
    content_image_tag "pages/#{@page.base_slug}/#{path}", options
  end

  def screen_image_tag(path, options = {})
    content_image_tag "pages/skyblip-go/#{path}", options
  end

  def content_image_tag(path, options = {})
    width, height = Content::Image.dimensions(path)
    image_tag path, { width:, height: }.merge(options)
  end

  def offer_link(price, url, **html_options)
    store = STORES.fetch(URI(url).host)
    html_options = html_options.merge(class: token_list("offer-price", html_options[:class]), target: "_blank", rel: "sponsored")

    link_to url, html_options do
      safe_join [ tag.span(price, class: "offer-amount"), tag.span(store, class: "offer-store") ], " "
    end
  end

  def country_tabs(names)
    country_tab_labels(names) { |name| name }
  end

  def country_flag_tabs(names)
    country_tab_labels(names, titled: true) { |name| tag.span(name, class: "visually-hidden") }
  end

  def seeed_promo_code
    tag.span class: "offer-code" do
      safe_join [ t("promo_code.with"), promo_code_button(Rails.configuration.x.seeed.promo_code) ], " "
    end
  end

  private
    def visitor_country
      if request.remote_ip.present?
        Maxmind::GeoliteCityDatabase.lookup(request.remote_ip)&.country&.iso_code&.downcase
      end
    end

    def browser_countries = accept_language_tags.filter_map { it.split("-").drop(1).find { |part| part.match?(/\A[a-z]{2}\z/) } }.uniq

    def store_country_for(country, available)
      return unless country

      country.presence_in(available) || NEARBY_STORE_COUNTRIES[country]&.presence_in(available)
    end

    def preferred_country(available)
      country = visitor_country
      if country
        store_country_for(country, available)
      else
        browser_countries.lazy.filter_map { store_country_for(it, available) }.first
      end
    end

    def country_tab_labels(names, titled: false)
      available = names.keys.map(&:to_s)
      checked = preferred_country(available) || available.first

      safe_join names.map { |code, name|
        tag.label(title: (name if titled)) do
          safe_join [ tag.input(type: "radio", name: "country", value: code, checked: code.to_s == checked), image_tag("flags/#{code}.svg", alt: "", class: "flag", width: 18, height: 12), yield(name) ]
        end
      }
    end

    def promo_code_button(code)
      tag.button type: "button", class: "promo-code", data: {
        controller: "copy-to-clipboard", action: "copy-to-clipboard#copy",
        copy_to_clipboard_content_value: code, copy_to_clipboard_success_class: "promo-code--copied"
      } do
        safe_join [
          tag.code(code),
          tag.span(t("promo_code.copy"), class: "promo-code-copy"),
          tag.span(t("promo_code.copied"), class: "promo-code-copied", aria: { live: "polite" })
        ]
      end
    end

    def open_outbound_link(opening_tag)
      return opening_tag unless opening_tag.match?(/href\s*=\s*["']?(?:https?:)?\/\//i)

      link = Nokogiri::HTML5.fragment("#{opening_tag}</a>").at_css("a")
      if link && Content.outbound_url?(link["href"])
        link["target"] = "_blank"
        link["rel"] = "noopener" if link["rel"].blank?
        link.to_html.delete_suffix("</a>")
      else
        opening_tag
      end
    end

    def stack_table(html)
      table = Nokogiri::HTML5.fragment(html).at_css("table")

      if table.css("thead tr").one? && table.classes.exclude?("offers") && wider_than_a_phone?(table)
        table.add_class("stacked")
        label_cells(table)
        table.to_html
      else
        html
      end
    end

    def wider_than_a_phone?(table)
      rows = table.css("tbody tr").map { |row| row.element_children.map { it.text.squish.length } }
      columns = rows.map(&:size).max.to_i
      columns.times.sum { |index| rows.filter_map { it[index] }.max } > PHONE_TABLE_CHARACTERS
    end

    def label_cells(table)
      labels = table.css("thead th, thead td").map { it.text.squish }

      table.css("tbody tr").each do |row|
        column = 0
        row.element_children.each do |cell|
          span = (cell["colspan"] || 1).to_i
          cell["data-label"] = labels[column] if cell.name == "td" && span == 1 && labels[column].present?
          column += span
        end
      end
    end

    def find_page(slug)
      page = Content::Page.find_by(base_slug: slug) || Content::Page.find_by(base_slug: slug, locale: I18n.default_locale)
      raise Decant::FileNotFound, "Couldn't find Content::Page with 'base_slug'=#{slug} and 'locale'=#{I18n.locale}" unless page

      page
    end
end
