class PresentationsController < ApplicationController
  allow_unauthenticated_access
  skip_around_action :switch_locale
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
    @presentation = Presentation.find_by(token: params[:token]) if params[:token].present?

    if @presentation
      @presentation_style = Presentation::Style.current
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
end
