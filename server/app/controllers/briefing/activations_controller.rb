class Briefing::ActivationsController < Briefing::ApplicationController
  def show
    @hints = Briefing::SetupHints.new(intent: "activate")
    render "briefing/setups/show"
  end
end
