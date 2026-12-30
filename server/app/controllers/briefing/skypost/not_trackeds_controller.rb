class Briefing::Skypost::NotTrackedsController < Briefing::ApplicationController
  include MachineEndpoint

  def show
    list = Skypost::NotTrackedList.current
    if list
      expires_in 1.hour, public: true
      send_data list.binary, type: "application/octet-stream", filename: "skypost-not-tracked.bin", disposition: "inline"
    else
      Skypost::RefreshNotTrackedListJob.enqueue_if_needed
      head :service_unavailable
    end
  end
end
