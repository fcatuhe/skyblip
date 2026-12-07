class Unit::Proposal
  include ActiveModel::API
  include ActiveModel::Attributes

  DEVICE_FIELDS = %i[aircraft_type callsign aircraft_address flarm_id alarm units plot mode_s power_switch panel_drive].freeze
  FIELDS = [ :channel, :profile, :screen_test, *DEVICE_FIELDS ].freeze

  attr_reader :unit

  attribute :screen_test, :boolean
  (FIELDS - [ :screen_test ]).each { attribute it, :string }

  def initialize(unit, attributes = {})
    @unit = unit
    super(attributes)
  end

  def linkable? = /\A(go|bravo)-\h+\z/.match?(unit.slug.to_s)
  def screen_testable? = unit.slug.to_s.start_with?("go-")
  def device_fields = attributes.slice(*DEVICE_FIELDS.map(&:to_s)).compact_blank
  def channel_proposed = channel.presence_in(Unit::TRACKS)
  def screen_test_proposed? = screen_test && screen_testable?
  def proposed? = device_fields.any? || profile.present? || channel_proposed.present? || screen_test_proposed?
end
