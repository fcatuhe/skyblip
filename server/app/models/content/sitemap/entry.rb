class Content::Sitemap::Entry
  attr_reader :page, :base_url

  def initialize(page, alternates: nil, base_url: Rails.application.config.x.public_url)
    @page = page
    @alternate_pages = alternates
    @base_url = base_url
  end

  def canonical_url
    Content.canonical_url(page.url_path, host: base_url)
  end

  def last_modified = page.updated_on.iso8601

  def alternates
    pages = @alternate_pages || Content::Page.all.select { it.base_slug == page.base_slug && !it.noindex? }
    urls = I18n.available_locales.each_with_object({}) do |locale, map|
      if (match = pages.find { it.locale == locale })
        map[locale.to_s] = Content.canonical_url(match.url_path, host: base_url)
      end
    end
    if (default_url = urls[I18n.default_locale.to_s])
      urls["x-default"] = default_url
    end
    urls
  end
end
