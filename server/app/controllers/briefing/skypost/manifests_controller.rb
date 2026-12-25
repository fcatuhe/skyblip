class Briefing::Skypost::ManifestsController < Briefing::Skypost::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    pairs = Release.skypost_shelf
    entries = pairs.map { |release, file| entry_for(release, file) }
    production_pair = pairs.find { |release, _file| release.stable? }
    development_pair = pairs.find { |release, _file| release.main_development? }
    latest = {
      production: production_pair ? entry_for(*production_pair) : nil,
      development: development_pair ? entry_for(*development_pair) : nil
    }
    expires_in 5.minutes, public: true
    render json: { product: "skypost", latest:, releases: entries }
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    render json: { error: "unavailable" }, status: :service_unavailable
  end

  private
    def entry_for(release, file)
      {
        tag: release.tag,
        version: release.version,
        track: release.track,
        key: release.key,
        committed_at: release.committed_at.utc.iso8601,
        file:,
        size: release.asset_size(file),
        sha256: release.asset_sha256(file),
        url: release_asset_url(release_tag: release.tag, file:)
      }
    end
end
