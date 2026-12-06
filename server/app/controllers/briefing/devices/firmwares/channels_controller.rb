class Briefing::Devices::Firmwares::ChannelsController < Briefing::ApplicationController
  def show
    @slug = params[:device_slug]
  end
end
