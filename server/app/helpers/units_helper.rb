module UnitsHelper
  UNITS_LISTED = 10
  FIRMWARE_SOURCES = { "read" => "reported", "installed" => "installed", "attested" => "signed" }.freeze
  FIRMWARE_SOURCE_TONES = { "read" => :muted, "installed" => :muted, "attested" => :ok }.freeze
  KEY_STATUS_TONES = { "active" => :ok, "pending" => :warn, "revoked" => :muted }.freeze
  CHANNEL_SOURCES = { "unit" => "held by the unit", "browser" => "chosen in a browser", "track" => "the track it runs" }.freeze
  PAIRING_SOURCES = { "read" => "read from the unit", "inferred" => "inferred from events" }.freeze
  MODELS = { "go" => "Go", "bravo" => "Bravo", "skypost" => "skyPost" }.freeze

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

  def unit_name(unit) = unit.slug || unit.device_id

  def unit_model(unit)
    if (model = MODELS[unit.product])
      if unit.go? && unit.plus?
        "#{model}+"
      elsif unit.skypost? && unit.deck?
        "#{model} Deck"
      else
        model
      end
    end
  end

  def unit_activation(unit)
    if unit.activated?
      admin_status("activated", :ok)
    elsif unit.go? || unit.skypost? || unit.product.nil?
      admin_status("not activated", :muted)
    end
  end

  def unit_channel(unit)
    if unit.channel && unit.channel_from
      safe_join([ unit.channel, unit_aside(CHANNEL_SOURCES.fetch(unit.channel_from)) ], " ")
    elsif unit.channel
      unit.channel
    else
      admin_none("not read")
    end
  end

  def unit_pairing(unit)
    if unit.pairing_source.nil?
      admin_none("not read")
    else
      partner = unit.partner if unit.paired_tag
      named =
        if partner then link_to(unit_name(partner), admin_unit_path(partner), class: "mono")
        elsif unit.paired_tag then tag.span(format("%04X", unit.paired_tag), class: "mono")
        else "none"
        end
      safe_join([ named, unit_aside(PAIRING_SOURCES.fetch(unit.pairing_source)) ], " ")
    end
  end

  def public_key_details(public_key)
    tag.details(class: "admin-key") do
      tag.summary(public_key.first(8), class: "mono", title: public_key) + tag.code(public_key)
    end
  end

  def unit_visitor_links(visitor_tokens)
    tag.span(safe_join(visitor_tokens.map { link_to it.first(8), admin_analytics_visitor_path(it) }, ", "), class: "mono")
  end

  def unit_links(units)
    links = units.first(UNITS_LISTED).map { |unit| link_to unit_name(unit), admin_unit_path(unit), class: "mono" }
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

  def unit_keys_status(unit, shared:)
    if shared then admin_status("shared", :alert)
    elsif unit.keys.any?(&:pending?) then admin_status("pending", :warn)
    elsif unit.active_key then admin_status("active", :ok)
    else admin_none
    end
  end

  def unit_firmware_summary(record)
    if record
      tag.span(unit_version(record), class: "mono") + tag.div(safe_join([ unit_aside(unit_build(record)), firmware_source(record) ], " "), class: "admin-under")
    else
      admin_none
    end
  end

  def unit_aside(text) = tag.small(text, class: "quiet")
end
