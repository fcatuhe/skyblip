class Briefing::ReleasesController < Briefing::ApplicationController
  include MachineEndpoint

  def show
    manifest = Briefing::ReleaseManifest.new(Release.published).latest_for(
      params[:product],
      url_for_asset: ->(release, file) { release_asset_url(release_tag: release.tag, file:) }
    )
    expires_in Briefing::ReleaseManifest::FRESH_FOR, public: true
    render json: manifest
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    render json: { error: "unavailable" }, status: :service_unavailable
  end
end
