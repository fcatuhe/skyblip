module PresentationsHelper
  def presentation_style_tag(css)
    sanitized = Presentation::Markup.sanitize_css(css)
    return if sanitized.blank?

    content_tag(:style, sanitized.html_safe, "data-turbo-track": "dynamic")
  end

  def presentation_body_html(translation)
    translation.sanitized_body.html_safe
  end

  def presentation_share_path(translation, preview: nil)
    presentation_path(
      slug: translation.slug,
      key: translation.presentation.token,
      preview: preview.presence
    )
  end

  def presentation_share_url(translation)
    presentation_url(
      slug: translation.slug,
      key: translation.presentation.token
    )
  end

  def presentation_switcher_translations(presentation)
    by_locale = presentation.ordered_translations.index_by { it.locale.to_sym }
    switcher_locales.filter_map { by_locale[it] }
  end
end
