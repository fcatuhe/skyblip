class Briefing::Devices::HandoffsController < Briefing::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    expires_in 1.day, public: true
    send_data Briefing::Handoff.code(page_url(params[:device_slug])), type: "image/svg+xml", disposition: :inline
  end

  private
    def page_url(slug)
      if Briefing::Product.of_slug(slug)&.ground?
        briefing_skypost_station_url(slug)
      else
        briefing_device_url(slug)
      end
    end
end
