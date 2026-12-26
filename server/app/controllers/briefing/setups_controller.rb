class Briefing::SetupsController < Briefing::ApplicationController
  def show
    @hints = Briefing::SetupHints.from_params(params.permit(*Briefing::SetupHints::PARAMS))
  end
end
