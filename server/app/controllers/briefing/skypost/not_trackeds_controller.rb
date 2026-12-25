class Briefing::Skypost::NotTrackedsController < Briefing::Skypost::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    list = Skypost::NotTrackedList.current
    if list
      expires_in 1.hour, public: true
      send_data list.binary, type: "application/octet-stream", filename: "skypost-not-tracked.bin", disposition: "inline"
    else
      head :service_unavailable
    end
  end
end
