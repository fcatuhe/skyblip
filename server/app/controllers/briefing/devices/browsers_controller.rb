class Briefing::Devices::BrowsersController < Briefing::ApplicationController
  def show
    @slug = params[:device_slug]
  end
end
