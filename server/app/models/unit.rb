class Unit < ApplicationRecord
  include Activating, Reporting, Pairing

  TRACKS = %w[release beta development].freeze

  MANUFACTURER_PREFIX = 0x00
  BLUETOOTH_TAGS = 0..0xFFFF
  PENDING_KEYS_KEPT = 5
  PENDING_PREFIXES = { "go" => "activate-go", "bravo" => "bravo", "skypost" => "activate-post" }.freeze

  has_many :keys, dependent: :destroy
  has_one :active_key, -> { active }, class_name: "Unit::Key"
  has_many :firmwares, dependent: :destroy
  has_one :latest_firmware, -> { newest_first }, class_name: "Unit::Firmware"

  enum :product, %w[go bravo skypost].index_by(&:itself), validate: { allow_nil: true }
  enum :variant, %w[standard plus deck].index_by(&:itself), validate: { allow_nil: true }
  enum :channel, TRACKS.index_by(&:itself), prefix: true, validate: { allow_nil: true }
  enum :channel_from, %w[unit browser track].index_by(&:itself), prefix: true, validate: { allow_nil: true }

  validates :device_id, uniqueness: true, format: { with: Activation::DEVICE_ID }
  validates :bluetooth_tag, inclusion: { in: BLUETOOTH_TAGS }, allow_nil: true

  scope :newest_seen_first, -> { order(updated_at: :desc, id: :desc) }

  def self.panels
    where.not(panel: nil).pluck(:panel, :panel_vcoms).group_by(&:first).map do |panel, rows|
      { panel:, units: rows.size, vcoms: rows.flat_map(&:last).uniq.sort }
    end.sort_by { [ -it[:units], it[:panel] ] }
  end

  def self.with_slug(slug)
    if (serial = slug.to_s[/\Ago-#{format("%02x", MANUFACTURER_PREFIX)}(\h{4})\z/, 1])
      where(product: [ nil, "go" ], serial: serial.hex)
    elsif (serial = slug.to_s[/\Apost-#{format("%02x", MANUFACTURER_PREFIX)}(\h{4})\z/, 1])
      skypost.where(serial: serial.hex)
    elsif (tag = slug.to_s[/\Aactivate-(?:go-)?(\h{4})\z/, 1])
      go.where(serial: nil, bluetooth_tag: tag.hex)
    elsif (tag = slug.to_s[/\Aactivate-post-(\h{4})\z/, 1])
      skypost.where(serial: nil, bluetooth_tag: tag.hex)
    elsif (tag = slug.to_s[/\Abravo-(\h{4})\z/, 1])
      bravo.where(bluetooth_tag: tag.hex)
    else
      none
    end
  end

  def bind(public_key, **seen)
    key = keys.find_or_initialize_by(public_key:)
    renewed = key.persisted?
    if key.revoked?
      key.update!(seen)
    else
      key.update!(status: bound_to?(key) ? :active : :pending, **seen)
    end
    key.touch unless key.saved_changes?
    touch
    forget_old_pending_keys if key.pending?
    Rails.event.notify("unit_key.bound", unit_id: id, device: slug, status: key.status, release: key.release, version: key.version, renewed:)
    key
  end

  def attest_firmware(version:, release:, product: nil, variant: nil, **seen)
    firmware = transaction do
      if product
        identify(product:, variant:, version:, source: "attested", **seen)
      else
        touch
      end
      record_firmware(version:, release:, variant:, source: "attested")
    end
    Rails.event.notify "unit.firmware_attested", unit_id: id, device: slug, version:, release:, variant:, changed: firmware.previously_new_record?
    firmware
  end

  def identify(product:, variant:, version:, source:, **seen)
    before = self.variant
    update!({ updated_at: Time.current, product:, variant: }.merge(seen))
    if before && before != variant
      Rails.event.notify "unit.variant_changed", unit_id: id, device: slug, from: before, to: variant, version:, source:
    end
  end

  def record_firmware(version:, release:, source:, variant: nil, at: Time.current, track: nil, bootloader: nil)
    latest = firmwares.newest_first.first
    if latest&.continued_by?(version:, release:, source:, variant:)
      latest.continue(source:, variant:, at:, track:, bootloader:)
    elsif source != "read" || latest.nil? || latest.precedes?(at)
      firmwares.create!(version:, release:, variant:, source:, track:, bootloader:, read_at: (at if source == "read"),
        created_at: at, updated_at: at)
    end
  end

  def record_panel(bytes)
    read = Unit::Panel.new(bytes)
    vcoms = panel == read.id ? panel_vcoms : []
    update_columns(panel: read.id, panel_vcoms: (vcoms | [ read.vcom ]).sort)
  end

  def panel_lot = (Unit::Panel.new(panel).lot if panel)

  def address = (format("%02X%04X", MANUFACTURER_PREFIX, serial) if activated?)

  def slug
    if activated?
      "#{skypost? ? "post" : "go"}-#{address.downcase}"
    elsif bluetooth_tag && product
      "#{PENDING_PREFIXES.fetch(product)}-#{format("%04x", bluetooth_tag)}"
    end
  end

  private
    def bound_to?(key)
      active = keys.active.first
      active.nil? || active == key
    end

    def forget_old_pending_keys
      keys.pending.order(updated_at: :desc, id: :desc).offset(PENDING_KEYS_KEPT).destroy_all
    end
end
