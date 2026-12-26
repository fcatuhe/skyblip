class Briefing::InstallersController < Briefing::ApplicationController
  def show
    @installers = Briefing::ReleaseManifest.new(Release.published).installers(channel: params[:channel])
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    @unavailable = true
  end
end
