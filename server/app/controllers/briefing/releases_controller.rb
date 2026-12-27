class Briefing::ReleasesController < Briefing::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def index
    manifest = Briefing::ReleaseManifest.current(locale: I18n.locale)
    expires_in Briefing::ReleaseManifest::FRESH_FOR, public: true
    response.headers["Vary"] = "Accept-Language, Cookie"
    render json: manifest
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    render json: { error: "unavailable" }, status: :service_unavailable
  end
end
