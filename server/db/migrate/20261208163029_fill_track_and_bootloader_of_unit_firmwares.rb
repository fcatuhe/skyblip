class FillTrackAndBootloaderOfUnitFirmwares < ActiveRecord::Migration[8.1]
  DEVELOPMENT_KEY = Release::KEYS.fetch("development")

  def up
    betas = Release.beta_builds(Release.published)
    Unit.includes(:firmwares).find_each do |unit|
      reads = Event.where(name: "device.read").where(Event.field("payload.device_id").eq(unit.device_id)).order(:occurred_at, :id)
        .map { |event| [ event.occurred_at, event.payload.to_h.stringify_keys ] }
      stretches = unit.firmwares.sort_by { [ it.created_at, it.id ] }
      stretches.each_with_index do |firmware, index|
        ending = stretches[index + 1]&.created_at
        at, read = reads.reverse.find do |occurred_at, payload|
          payload["version"] == firmware.version && payload["release"] == firmware.release && (ending.nil? || occurred_at < ending)
        end
        if read
          firmware.update_columns(track: track_of(read, betas) || firmware.track, bootloader: bootloader_of(read) || firmware.bootloader, read_at: at)
        end
      end
    end
  end

  def down
  end

  private
    def track_of(read, betas)
      if read["track"]
        read["track"]
      elsif read["key"]
        if read["key"] == DEVELOPMENT_KEY
          "development"
        elsif betas.include?(read["running"] || read["version"])
          "beta"
        else
          "release"
        end
      end
    end

    def bootloader_of(read)
      keys = read["bootloader_keys"]&.split || [ read["key"] ].compact
      if read["bootloader"]
        read["bootloader"]
      elsif keys.any?
        keys.include?(DEVELOPMENT_KEY) ? "development" : "production"
      end
    end
end
