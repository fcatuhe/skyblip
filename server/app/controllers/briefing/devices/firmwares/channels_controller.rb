class Briefing::Devices::Firmwares::ChannelsController < Briefing::ApplicationController
  def show
    @slug = params[:device_slug]
    redirect_to briefing_device_firmware_path(device_slug: @slug) if Briefing::Product.of_slug(@slug).ground?
  end
end
