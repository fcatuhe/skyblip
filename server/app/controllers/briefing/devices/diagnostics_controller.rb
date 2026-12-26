class Briefing::Devices::DiagnosticsController < Briefing::ApplicationController
  def show
    @slug = params[:device_slug]
    @product = Briefing::Product.of_slug(@slug)
  end
end
