class BackfillTrackOfUnitFirmwares < ActiveRecord::Migration[8.1]
  class Firmware < ActiveRecord::Base
    self.table_name = "unit_firmwares"
  end

  def up
    Firmware.where(track: nil, release: true).update_all(track: "release")
    Firmware.where(track: nil, release: false).update_all(track: "development")
  end

  def down
    Firmware.update_all(track: nil)
  end
end
