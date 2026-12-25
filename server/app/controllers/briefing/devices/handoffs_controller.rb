class Briefing::Devices::HandoffsController < Briefing::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    expires_in 1.day, public: true
    send_data Briefing::Handoff.code(briefing_device_url(params[:device_slug])), type: "image/svg+xml", disposition: :inline
  end
end
