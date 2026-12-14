class Admin::UnitsController < Admin::ApplicationController
  def index
    @activated_only = params[:activated].present?
    @counts = { all: Unit.count, activated: Unit.activated.count }
    units = @activated_only ? Unit.activated : Unit.all
    @units = units.includes(:active_key, :keys, :latest_firmware).newest_seen_first
    @sharing = Unit.where(id: Unit::Key.shared.select(:unit_id)).order(:serial).to_a
    @shared_ids = @sharing.to_set(&:id)
    @server_key = Identity::ServerKey.current if Identity::ServerKey.configured?
    @cap = Activation::Cap.current
    @panels = Unit.panels
  end

  def show
    @unit = Unit.find(params[:id])
    @keys = @unit.keys.order(created_at: :desc).to_a
    @others = @keys.index_with { it.other_units.to_a }
    @shared_keys, @pending_keys = @keys.select { @others[it].any? }, @keys.select(&:pending?)
    @firmwares = @unit.firmwares.newest_first.to_a
    @visitor_tokens = Ahoy::Visit.activating(@unit).distinct.pluck(:visitor_token)
  end
end
