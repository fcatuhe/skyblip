class Briefing::Skypost::ManifestsController < Briefing::Skypost::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    manifest = Skypost::Manifest.current(
      url_for_asset: ->(release, file) { release_asset_url(release_tag: release.tag, file:) }
    )
    expires_in 5.minutes, public: true
    render json: manifest
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    render json: { error: "unavailable" }, status: :service_unavailable
  end
end
