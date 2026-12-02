class Admin::Units::BetaController < Admin::ApplicationController
  before_action :set_unit

  def create
    @unit.enroll_in_beta
    redirect_to admin_unit_path(@unit), notice: "The briefing now offers this unit the beta builds and settings."
  end

  def destroy
    @unit.withdraw_from_beta
    redirect_to admin_unit_path(@unit), notice: "The briefing no longer offers this unit the beta builds and settings."
  end

  private
    def set_unit
      @unit = Unit.find(params[:unit_id])
    end
end
