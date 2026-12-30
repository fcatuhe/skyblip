class Briefing::Setups::HandoffsController < Briefing::ApplicationController
  include MachineEndpoint

  rate_limit to: 60, within: 1.minute, by: -> { client_network }, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }

  def show
    if (handoff = Briefing::Handoff.from(params))
      expires_in 1.day, public: true
      send_data handoff.code(briefing_setup_url(handoff.to_query)), type: "image/svg+xml", disposition: :inline
    else
      head :not_found
    end
  end
end
