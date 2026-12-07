class HearPanelsOfUnits < ActiveRecord::Migration[8.1]
  def up
    Event.where(name: "device.read").find_each do |event|
      payload = event.payload.to_h.stringify_keys
      if Unit::Panel::BYTES.match?(payload["panel"].to_s)
        Unit.find_by(device_id: payload["device_id"])&.record_panel(payload["panel"])
      end
    end
  end

  def down
    Unit.update_all(panel: nil, panel_vcoms: [])
  end
end
