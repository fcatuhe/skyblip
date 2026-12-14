class Briefing::Devices::ScreenTestsController < Briefing::ApplicationController
  def show
    @slug = params[:device_slug]
  end
end
