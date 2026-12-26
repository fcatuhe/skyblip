class Briefing::FirmwaresController < Briefing::ApplicationController
  def show
    releases = Release.published
    @images = Briefing::ReleaseManifest.new(releases).images
    @beta_builds = Release.beta_builds(releases)
    @changelog = Release.changelog(releases, I18n.locale)
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    @unavailable = true
  end
end
