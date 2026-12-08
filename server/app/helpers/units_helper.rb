module UnitsHelper
  UNITS_LISTED = 10
  FIRMWARE_SOURCES = { "read" => "reported by a browser", "installed" => "installed from the briefing app", "attested" => "signed by the unit" }.freeze
  FIRMWARE_SOURCE_TONES = { "read" => :muted, "installed" => :muted, "attested" => :ok }.freeze
  KEY_STATUS_TONES = { "active" => :ok, "pending" => :warn, "revoked" => :muted }.freeze

  def unit_build(record)
    case record
    when Unit::Firmware then record.track || "not read"
    when Unit::Key then record.release ? "release" : "development"
    end
  end

  def unit_version(record)
    if record.try(:track_release?) && (triple = record.version.to_s[/\A(\d+\.\d+\.\d+)(?:[.+]\d+)?\z/, 1])
      "v#{triple}"
    else
      record&.version
    end
  end

  def unit_channel(unit)
    case unit.channel_from
    when "unit" then "#{unit.channel}, held by the unit"
    when "browser" then "#{unit.channel}, chosen in a browser, the firmware cannot hold it"
    when "track" then "#{unit.channel}, nobody chose: the track it runs"
    else "not read yet"
    end
  end

  def unit_pairing(unit)
    if unit.pairing_source.nil?
      "not read yet"
    elsif unit.paired_tag.nil?
      "none, #{unit_pairing_source(unit)}"
    else
      partner = unit.partner
      named = partner ? link_to(unit_label(partner), admin_unit_path(partner), class: "mono") : tag.span(format("%04X", unit.paired_tag), class: "mono")
      safe_join([ named, ", #{unit_pairing_source(unit)}" ])
    end
  end

  def unit_pairing_source(unit)
    unit.pairing_inferred? ? "inferred from the events before units told their pairing" : "read from the unit"
  end

  def unit_label(unit) = unit.address || unit.slug || unit.device_id

  def unit_product(unit) = BriefingHelper::DEVICE_NAMES[unit.product]

  def unit_visitor_links(visitor_tokens)
    tag.span(safe_join(visitor_tokens.map { link_to it.first(8), admin_analytics_visitor_path(it) }, ", "), class: "mono")
  end

  def unit_links(units)
    links = units.first(UNITS_LISTED).map { |unit| link_to unit_label(unit), admin_unit_path(unit), class: "mono" }
    more = units.size - UNITS_LISTED
    if more > 0
      safe_join(links, ", ") + ", and #{more} more"
    else
      safe_join(links, ", ")
    end
  end

  def unit_firmware(unit) = unit.latest_firmware || unit.active_key

  def panel_lot(panel) = (tag.span(Unit::Panel.new(panel).lot, title: panel) if panel)

  def panel_vcoms(vcoms) = tag.span(vcoms.join(", "), class: "mono")

  def firmware_source(record)
    case record
    when Unit::Firmware then admin_status(FIRMWARE_SOURCES.fetch(record.source), FIRMWARE_SOURCE_TONES.fetch(record.source))
    when Unit::Key then "registered with"
    end
  end

  def unit_key_status(key, shared:)
    status = admin_status(key.status, KEY_STATUS_TONES.fetch(key.status))
    if shared
      safe_join([ status, admin_status("shared", :alert) ], " ")
    else
      status
    end
  end
end
