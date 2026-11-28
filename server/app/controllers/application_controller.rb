class ApplicationController < ActionController::Base
  include Authentication
  include Localized
  include Tracing

  stale_when_importmap_changes

  after_action :track_action, unless: -> { Ahoy.api_only || prefetch? }
  after_action :tell_assets_digest

  private
    def tell_assets_digest
      response.set_header("X-Assets-Digest", helpers.assets_digest) if response.media_type == "text/html"
    end

    def track_action
      ahoy.track [ controller_name, action_name ].join("#"), request.path_parameters
    end

    def prefetch? = request.headers["X-Sec-Purpose"] == "prefetch"
end
