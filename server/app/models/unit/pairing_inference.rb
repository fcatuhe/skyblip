class Unit::PairingInference
  ARMED_BEFORE = 2.minutes

  def record
    evidence.sort_by(&:last).each { |go, bravo, at| pair(go, bravo, at) }
  end

  private
    def evidence = paired_in_app + set_up_together

    def paired_in_app
      noticed("paired").filter_map do |paired|
        go = unit_of(paired.device)
        bravo = armed_before(paired) || sole(read_in(paired.browser).select(&:bravo?))
        [ go, bravo, paired.occurred_at ] if go&.go? && bravo&.bravo?
      end
    end

    def set_up_together
      reads.group_by(&:browser).filter_map do |browser, seen|
        units = read_in(browser)
        go, bravo = sole(units.select(&:go?)), sole(units.select(&:bravo?))
        [ go, bravo, [ go, bravo ].map { first_read(seen, it) }.max ] if go && bravo
      end
    end

    def armed_before(paired)
      armed = noticed("pair_armed").select do
        it.browser == paired.browser && it.occurred_at.between?(paired.occurred_at - ARMED_BEFORE, paired.occurred_at)
      end
      unit_of(armed.last.device) if armed.any?
    end

    def first_read(seen, unit) = seen.find { it.payload["device_id"] == unit.device_id }.occurred_at

    def read_in(browser) = reads.select { it.browser == browser }.filter_map { units_by_device_id[it.payload["device_id"]] }.uniq

    def sole(units) = (units.first if units.one?)

    def pair(go, bravo, at)
      if go.bluetooth_tag && bravo.bluetooth_tag && !go.pairing_read? && !bravo.pairing_read?
        Unit.go.where(paired_tag: bravo.bluetooth_tag).where.not(id: go.id)
          .or(Unit.bravo.where(paired_tag: go.bluetooth_tag).where.not(id: bravo.id))
          .each { it.record_pairing(nil, source: "inferred", at:) }
        go.record_pairing(bravo.bluetooth_tag, source: "inferred", at:)
        bravo.record_pairing(go.bluetooth_tag, source: "inferred", at:)
      end
    end

    def unit_of(slug)
      device_id = reads.reverse.find { it.device == slug }&.payload&.dig("device_id")
      units_by_device_id[device_id] || Unit.with_slug(slug).to_a.then { it.first if it.one? }
    end

    def noticed(key)
      (@noticed ||= Event.where(name: "device.noticed").where(Event.field("payload.during").eq("pair")).order(:occurred_at, :id).to_a)
        .select { it.payload["key"] == key && it.browser }
    end

    def reads = @reads ||= Event.where(name: "device.read").order(:occurred_at, :id).to_a.select { it.browser && it.payload["device_id"] }

    def units_by_device_id = @units_by_device_id ||= Unit.where(device_id: reads.map { it.payload["device_id"] }.uniq).index_by(&:device_id)
end
