class PresentationsController < ApplicationController
  REFUSED_PATH_LIMIT = 300

  allow_unauthenticated_access
  rate_limit to: 30, within: 1.minute, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }

  layout "presentation"

  before_action :set_presentation_headers
  before_action :allow_inline_slide_styles

  content_security_policy do |policy|
    policy.script_src :self
    policy.style_src :self, :unsafe_inline
    policy.img_src :self, :data
    policy.connect_src :self
    policy.frame_src :none
    policy.object_src :none
    policy.base_uri :self
    policy.frame_ancestors :self
  end

  def show
    key = params[:key] if params[:key].is_a?(String) && params[:key].present?
    @presentation = Presentation.includes(:translations).find_by(token: key) if key

    if @presentation
      @preview = params[:preview].presence_in(available_locales)
      @translation = resolve_translation(@presentation)
      @presentation_style = Presentation::Style.current
      I18n.locale = @translation.locale
    else
      Rails.event.notify "presentation.access_refused", path: request.path.first(REFUSED_PATH_LIMIT),
        reason: params[:key].present? ? "invalid_key" : "missing_key"
      render :forbidden, status: :forbidden
    end
  end

  private
    def set_presentation_headers
      response.set_header("X-Robots-Tag", "noindex, nofollow, noarchive")
      response.set_header("Referrer-Policy", "no-referrer")
      response.set_header("Cache-Control", "private, no-store")
    end

    def allow_inline_slide_styles
      request.content_security_policy_nonce_directives = %w[script-src]
    end

    def track_action
      return if @preview || @presentation.nil?

      ahoy.track "presentations#show", controller: "presentations", action: "show",
        presentation_id: @presentation.id, locale: @translation.locale, slug: @translation.slug
    end

    def resolve_translation(presentation)
      if @preview && (previewed = presentation.translation_for(@preview))
        return previewed
      end

      preferred = [ cookies[:locale], *browser_locales ].compact.uniq
      preferred.lazy.filter_map { presentation.translation_for(it) }.first ||
        translation_for_slug(presentation) ||
        presentation.default_translation
    end

    def translation_for_slug(presentation)
      slug = params[:slug].presence
      presentation.ordered_translations.find { it.slug == slug } if slug
    end

    def default_url_options = {}
end
