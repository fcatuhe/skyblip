class PresentationsController < ApplicationController
  allow_unauthenticated_access
  skip_after_action :track_action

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
    @presentation = Presentation.includes(:translations).find_by(token: params[:key]) if params[:key].present?

    if @presentation
      @translation = @presentation.translation_for(I18n.locale)
      if @translation
        @presentation_style = Presentation::Style.current
        @preview = params[:preview].present?
      else
        fallback = fallback_translation(@presentation)
        redirect_to presentation_path(slug: fallback.slug, locale: fallback.locale_parameter, key: @presentation.token)
      end
    else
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

    def fallback_translation(presentation)
      preferred = [ cookies[:locale], *browser_locales, I18n.default_locale.to_s ].compact.uniq
      preferred.lazy.filter_map { presentation.translation_for(it) }.first || presentation.default_translation
    end
end
