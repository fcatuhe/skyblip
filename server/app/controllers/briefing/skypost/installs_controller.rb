class Briefing::Skypost::InstallsController < Briefing::Skypost::ApplicationController
  def show
    @factory_release, @factory_file = Release.skypost_factory
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
  end
end
