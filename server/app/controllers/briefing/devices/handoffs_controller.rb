class Briefing::Devices::HandoffsController < Briefing::ApplicationController
  include MachineEndpoint

  rate_limit to: 60, within: 1.minute, by: -> { client_network }, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }

  def show
    expires_in 1.day, public: true
    send_data Briefing::Handoff.code(briefing_device_url(params[:device_slug])), type: "image/svg+xml", disposition: :inline
  end
end
