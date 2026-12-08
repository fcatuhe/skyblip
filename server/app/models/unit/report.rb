class Unit::Report
  include ActiveModel::API
  include ActiveModel::Attributes

  LONGEST_INSTALL = 1.day

  def self.chosen(payload)
    new(device_id: payload["device_id"], channel: payload["to"], channel_from: payload["held"] ? "unit" : "browser")
  end

  attribute :device_id, :string
  attribute :product, :string
  attribute :variant, :string
  attribute :version, :string
  attribute :release
  attribute :bluetooth_tag
  attribute :from, :string
  attribute :to, :string
  attribute :lasted_ms
  attribute :track, :string
  attribute :bootloader, :string
  attribute :channel, :string
  attribute :channel_from, :string
  attribute :panel, :string
  attribute :paired
  attribute :paired_tag

  validates :device_id, format: { with: Activation::DEVICE_ID }
  validates :product, inclusion: { in: Unit.products.keys }, on: :read
  validates :variant, inclusion: { in: Unit.variants.keys }, on: :read
  validates :version, format: { with: Activation::VERSION }, on: :read
  validates :release, inclusion: { in: [ true, false ] }, on: :read
  validates :bluetooth_tag, inclusion: { in: Unit::BLUETOOTH_TAGS }, on: :read
  validates :track, inclusion: { in: Unit::TRACKS }, allow_nil: true, on: :read
  validates :bootloader, inclusion: { in: Unit::Firmware.bootloaders.keys }, allow_nil: true, on: :read
  validates :channel, inclusion: { in: Unit.channels.keys }, allow_nil: true, on: :read
  validates :channel, inclusion: { in: Unit.channels.keys }, on: :channel
  validates :channel_from, inclusion: { in: Unit.channel_froms.keys }, allow_nil: true, on: :read
  validates :panel, format: { with: Unit::Panel::BYTES }, allow_nil: true, on: :read
  validates :paired, inclusion: { in: [ true, false ] }, on: :pairing
  validates :paired_tag, inclusion: { in: Unit::BLUETOOTH_TAGS }, if: :paired, on: :pairing
  validates :to, format: { with: Activation::VERSION }, on: :install
  validates :from, format: { with: Activation::VERSION }, allow_nil: true, on: :install
  validates :lasted_ms, numericality: { only_integer: true, in: 0..LONGEST_INSTALL.in_milliseconds }, allow_nil: true, on: :install

  def held_tag = (paired_tag if paired)
end
