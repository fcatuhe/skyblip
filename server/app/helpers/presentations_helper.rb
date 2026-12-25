module PresentationsHelper
  def presentation_style_tag(css)
    sanitized = Presentation::Markup.sanitize_css(css)
    return if sanitized.blank?

    content_tag(:style, sanitized.html_safe)
  end

  def presentation_body_html(presentation)
    presentation.sanitized_body.html_safe
  end
end
