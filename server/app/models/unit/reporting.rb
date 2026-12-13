module Unit::Reporting
  extend ActiveSupport::Concern

  class_methods do
    def hear_later(uuids, ip_address: nil)
      Unit::HearingJob.perform_later(uuids, ip_address) if uuids.any?
    end

    def hear_now(uuids, ip_address: nil)
      Event.where(uuid: uuids).order(:id).each do |event|
        payload = event.payload.to_h.stringify_keys
        report = Unit::Report.new(payload.slice(*Unit::Report.attribute_names))
        case event.name
        when "device.read" then report_read(report, at: event.occurred_at, ip_address:) if report.valid?(:read)
        when "device.installed" then report_install(report, at: event.occurred_at) if report.valid?(:install)
        when "device.pairing_read" then report_pairing(report, at: event.occurred_at) if report.valid?(:pairing)
        when "device.channel_chosen"
          chosen = Unit::Report.chosen(payload)
          report_channel(chosen, at: event.occurred_at) if chosen.valid?(:channel)
        end
      end
    end

    private
      def report_read(report, at:, ip_address:)
        transaction do
          unit = find_by(device_id: report.device_id) || heard_first(report.device_id, at, ip_address)
          unit&.read(report, at:)
        end
      end

      def report_install(report, at:)
        find_by(device_id: report.device_id)&.latest_firmware&.then do |firmware|
          if firmware.version == report.to && at >= firmware.created_at
            firmware.continue(source: "installed", at:, from_version: report.from, lasted_ms: report.lasted_ms)
          end
        end
      end

      def report_pairing(report, at:)
        find_by(device_id: report.device_id)&.record_pairing(report.held_tag, source: "read", at:)
      end

      def report_channel(report, at:)
        find_by(device_id: report.device_id)&.record_channel(report.channel, from: report.channel_from, at:)
      end

      def heard_first(device_id, at, ip_address)
        cap = Activation::Cap.current
        network = network_of(ip_address)
        if network.present? && reports_from(network) > cap.reported_units_per_network_per_day
          Rails.logger.info "Units: #{network} reported more than #{cap.reported_units_per_network_per_day} new units today, so #{device_id} waits"
          nil
        elsif reports_today > cap.reported_units_per_day
          Rails.logger.info "Units: more than #{cap.reported_units_per_day} new units reported today, so #{device_id} waits"
          nil
        else
          new(device_id:, created_at: at, updated_at: at)
        end
      end

      def reports_from(network) = Rails.cache.increment("unit-reports:#{network}", 1, expires_in: 24.hours).to_i

      def reports_today = Rails.cache.increment("unit-reports", 1, expires_in: 24.hours).to_i
  end

  def read(report, at:)
    if new_record? || (!activated? && at >= updated_at)
      identify(product: report.product, variant: report.variant, version: report.version, source: "read",
        bluetooth_tag: report.bluetooth_tag, updated_at: at)
    elsif at > updated_at
      update!(updated_at: at)
    end
    update!(bluetooth_tag: report.bluetooth_tag) if bluetooth_tag.nil?
    record_firmware(version: report.version, release: report.release, variant: report.variant, source: "read", at:,
      track: report.track, bootloader: report.bootloader)
    record_channel(report.channel, from: report.channel_from, at:) if report.channel
    record_panel(report.panel) if report.panel
  end

  def record_channel(channel, from:, at:)
    if channel_seen_at.nil? || at >= channel_seen_at
      update_columns(channel:, channel_from: from, channel_seen_at: at)
    end
  end
end
