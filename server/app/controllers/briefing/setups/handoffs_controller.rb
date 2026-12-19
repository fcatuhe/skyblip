class Briefing::Setups::HandoffsController < Briefing::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    if (handoff = Briefing::Handoff.from(params))
      expires_in 1.day, public: true
      send_data handoff.code(briefing_setup_url(handoff.to_query)), type: "image/svg+xml", disposition: :inline
    else
      head :not_found
    end
  end
end
