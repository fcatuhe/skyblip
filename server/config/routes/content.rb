scope module: :content do
  root "pages#show", slug: "index", format: false

  Content::Changelog::SLUGS.each do |expected_locale, slug|
    get slug, to: "changelogs#show", format: false,
      constraints: ->(request) {
        (request.path_parameters[:locale]&.to_sym || I18n.default_locale) == expected_locale
      }
  end

  get "/*slug", to: "pages#show", as: :page, format: /md/,
    constraints: ->(request) {
      slug = request.path_parameters[:slug]
      locale = request.path_parameters[:locale] || I18n.default_locale

      slug.split("/").first != "briefing" &&
        (Content::Page.routable?(slug, locale:) || Content::Negotiation.markdown?(request))
    }
end
