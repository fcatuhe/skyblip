class Briefing::SetupsController < Briefing::ApplicationController
  def show
    @hints = Briefing::SetupHints.from(params.permit(*Briefing::SetupHints::PARAMS))
  end
end
