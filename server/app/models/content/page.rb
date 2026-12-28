Content::Page = Decant.define(dir: Rails.root.join("content/pages"), ext: "html.erb") do
  DIGEST_INPUTS = %w[
    app/views/content/**/*
    app/views/shared/**/*
    app/helpers/**/*.rb
    app/models/content/**/*.rb
    config/locales/*.yml
    config/routes.rb
    content_images/**/*
    app/assets/images/**/*
  ].freeze
  DIGESTS = Concurrent::Map.new

  BLOG_RENAMED_ON = Date.new(2026, 12, 28)

  frontmatter :title
  frontmatter :description
  frontmatter :nav_title

  def self.all = @all ||= super

  def self.find_by(base_slug:, locale: I18n.locale)
    indexed(:by_base_slug) { |page, map| map[[ page.locale, page.base_slug ]] ||= page }[[ locale.to_sym, base_slug ]]
  end

  def self.find(slug, locale: I18n.locale)
    locale = locale.to_sym

    by_locale_and_param[[ locale, slug ]] ||
      raise(Decant::FileNotFound, "Couldn't find #{name} with 'slug'=#{slug} and 'locale'=#{locale}")
  end

  def self.routable?(slug, locale: I18n.default_locale)
    page = by_locale_and_param[[ locale.to_sym, slug ]]
    page.present? && page.base_slug != "index"
  end

  def self.at(path)
    path = path.to_s.delete_suffix("/").presence || "/"
    index = indexed(:by_path) do |page, map|
      map[page.url_path] ||= page
      map[page.markdown_path] ||= page
    end

    index[path] || index[path.sub(%r{\A(/[^/]+)?/blog(?=/|\.md\z|\z)}, '\1/articles')]
  end

  def self.by_locale_and_param
    indexed(:by_locale_and_param) { |page, map| map[[ page.locale, page.to_param ]] ||= page }
  end
  private_class_method :by_locale_and_param

  def self.indexed(key)
    entries = all
    @indexes = {} unless @indexes_source.equal?(entries)
    @indexes_source = entries
    @indexes[key] ||= entries.each_with_object({}) { |page, map| yield page, map }
  end
  private_class_method :indexed

  def self.read_in(locale)
    locale = locale.to_sym
    translated = all.select { it.locale == locale }
    slugs = translated.map(&:base_slug)
    untranslated = all.select { it.locale == I18n.default_locale && slugs.exclude?(it.base_slug) }

    (translated + untranslated).sort_by { it.base_slug == "index" ? "" : it.to_param }
  end

  def self.digest_for(locale)
    locale = locale.to_sym
    shared = shared_inputs_digest
    DIGESTS.compute_if_absent(locale) { compute_digest(locale, shared) }
  end

  def self.compute_digest(locale, shared)
    digest = Digest::SHA256.new
    digest.update(locale.to_s)
    digest.update("\0")
    digest.update(shared)
    digest.update("\0")
    digest.update(Content.canonical_url(""))
    digest.update("\0")
    digest.update(Rails.configuration.x.seeed.promo_code.to_s)
    digest.update("\0")
    digest.update(Rails.configuration.x.repository_url.to_s)
    digest.update("\0")
    digest.update(Rails.configuration.x.contact_email.to_s)
    digest.update("\0")
    digest.update(ReverseMarkdown::VERSION)
    digest.update("\0")
    digest.update(Nokogiri::VERSION)

    read_in(locale).reject { it.base_slug == "legal-notice" }.each do |page|
      digest.update("\0")
      digest.update(page.slug)
      digest.update("\0")
      digest.update(page.canonical_url)
      digest.update("\0")
      digest.file(page.path)
    end

    digest.hexdigest
  end
  private_class_method :compute_digest

  def self.shared_inputs_digest
    DIGESTS.compute_if_absent(:shared_inputs) do
      digest = Digest::SHA256.new
      DIGEST_INPUTS.flat_map { Rails.root.glob(it) }.select(&:file?).uniq.sort.each do |file|
        digest.update(file.relative_path_from(Rails.root).to_s)
        digest.update("\0")
        digest.file(file)
        digest.update("\0")
      end
      digest.hexdigest
    end
  end
  private_class_method :shared_inputs_digest

  def url_path
    @url_path ||= begin
      segments = [ locale_parameter, (to_param unless base_slug == "index") ].compact
      "/#{segments.join("/")}"
    end
  end

  def markdown_path
    @markdown_path ||= base_slug == "index" ? "#{url_path.delete_suffix("/")}/index.md" : "#{url_path}.md"
  end

  def canonical_url = Content.canonical_url(url_path)

  def feed_id
    if base_slug == "articles" || (frontmatter[:parent] == "articles" && published_on && published_on < BLOG_RENAMED_ON)
      Content.canonical_url(url_path.sub(%r{\A(/[^/]+)?/articles(?=/|\z)}, '\1/blog'))
    else
      canonical_url
    end
  end

  def markdown_url = Content.canonical_url(markdown_path)

  def markdown = @markdown ||= to_markdown

  def to_markdown
    html = I18n.with_locale(locale) { Content::PagesController.render(:show, assigns: { page: self }, layout: false, formats: :html) }

    Content::Markdown.new(html).to_markdown
  end

  def slug = @slug ||= super

  def locale
    @locale ||= begin
      suffix = slug[/\.([a-z]{2,3})\z/, 1]&.to_sym
      I18n.available_locales.include?(suffix) ? suffix : I18n.default_locale
    end
  end

  def locale_parameter
    locale unless locale == I18n.default_locale
  end

  def base_slug
    @base_slug ||= slug.delete_suffix(".#{locale}")
  end

  def to_param
    @to_param ||= frontmatter&.dig(:slug)&.to_s.presence || base_slug
  end

  def nav_label
    nav_title.presence || title
  end

  def updated_on
    Date.iso8601(frontmatter.fetch(:updated_on))
  end

  def published_on
    frontmatter[:published_on]&.then { Date.iso8601(it) }
  end

  def article? = published_on.present?

  def noindex? = frontmatter[:noindex] == true

  def parent
    frontmatter[:parent]&.then { self.class.find_by(base_slug: it, locale:) }
  end

  def reading_order
    @reading_order ||= sort_for_reading(self.class.all.select { it.locale == locale && it.frontmatter[:parent] == frontmatter[:parent] })
  end

  def reading_position = reading_order.index(self) + 1

  def previous_page
    if reading_position > 1
      reading_order[reading_position - 2]
    end
  end

  def next_page = reading_order[reading_position]

  def share_image = frontmatter[:share_image]

  def product = frontmatter[:product]

  def card_screen = frontmatter[:card_screen]

  def card_photo = frontmatter[:card_photo]

  def card_diagram = frontmatter[:card_diagram]

  def question = frontmatter[:question].presence

  def display_question = question || title

  def reading_minutes
    @reading_minutes ||= begin
      words = content.gsub(/<%.*?%>/m, " ").gsub(/<[^>]+>/, " ").scan(/\p{Alnum}+/).size
      [ (words / 220.0).ceil, 1 ].max
    end
  end

  def sources_count
    @sources_count ||= begin
      section = content[/<ul[^>]*class="[^"]*\bsources\b[^"]*"[^>]*>(.*?)<\/ul>/m, 1]
      section ? section.scan(/<li\b/).size : 0
    end
  end

  private
    def sort_for_reading(siblings)
      if order = listed_order
        siblings.sort_by { order.index(it.base_slug) || raise(KeyError, "#{it.base_slug} is missing from the reading order of #{frontmatter[:parent]}") }
      else
        siblings.sort_by { [ it.published_on, it.base_slug ] }
      end
    end

    def listed_order
      case frontmatter[:parent]
      when "guides" then %w[mount go-first-steps bravo-first-steps pair-tango radar instruments displays controls power phone updates radio timing gps traffic]
      when "easa/ads-l" then %w[easa/ads-l/registry easa/ads-l/callsign easa/ads-l/conformity easa/ads-l/nmea easa/ads-l/questions]
      when "compare" then %w[navigation-apps]
      end
    end
end
