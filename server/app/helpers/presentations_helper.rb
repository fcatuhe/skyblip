module PresentationsHelper
  def presentation_style_tag(css)
    sanitized = Presentation::Markup.sanitize_css(css)
    return if sanitized.blank?

    content_tag(:style, sanitized.html_safe)
  end

  def presentation_body_html(translation)
    translation.sanitized_body.html_safe
  end

  def presentation_share_path(translation, preview: false)
    presentation_path(
      slug: translation.slug,
      locale: translation.locale_parameter,
      key: translation.presentation.token,
      preview: (1 if preview)
    )
  end

  def presentation_share_url(translation)
    presentation_url(
      slug: translation.slug,
      locale: translation.locale_parameter,
      key: translation.presentation.token
    )
  end

  def presentation_alternate_paths(presentation)
    presentation.ordered_translations.each_with_object({}) do |translation, map|
      map[translation.locale] = presentation_share_path(translation)
    end
  end

  def presentation_switcher_translations(presentation)
    by_locale = presentation.ordered_translations.index_by { it.locale.to_sym }
    switcher_locales.filter_map { by_locale[it] }
  end
end
