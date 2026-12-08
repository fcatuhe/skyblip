class AddReadAtToUnitFirmwares < ActiveRecord::Migration[8.1]
  def change
    add_column :unit_firmwares, :read_at, :datetime
  end
end
