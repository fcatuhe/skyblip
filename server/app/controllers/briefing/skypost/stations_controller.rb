class Briefing::Skypost::StationsController < Briefing::Skypost::ApplicationController
  def index
    @not_tracked = Skypost::NotTrackedList.current
  end

  def show
    @slug = params[:slug]
    @unit = Unit.with_slug(@slug).first
    @not_tracked = Skypost::NotTrackedList.current
  end
end
