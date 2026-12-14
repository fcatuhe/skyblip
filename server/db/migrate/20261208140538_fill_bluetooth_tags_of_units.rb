class FillBluetoothTagsOfUnits < ActiveRecord::Migration[8.1]
  def up
    Unit.where(bluetooth_tag: nil).find_each do |unit|
      tag = Event.where(name: "device.read").where(Event.field("payload.device_id").eq(unit.device_id))
        .order(:occurred_at, :id).pluck(Event.field("payload.bluetooth_tag")).reverse.find { Unit::BLUETOOTH_TAGS.cover?(it) }
      unit.update_columns(bluetooth_tag: tag) if tag
    end
  end

  def down
  end
end
