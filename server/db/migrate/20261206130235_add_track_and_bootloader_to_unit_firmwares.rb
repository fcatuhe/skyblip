class AddTrackAndBootloaderToUnitFirmwares < ActiveRecord::Migration[8.1]
  def change
    add_column :unit_firmwares, :track, :string
    add_column :unit_firmwares, :bootloader, :string
  end
end
