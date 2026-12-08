class Unit::Firmware < ApplicationRecord
  SOURCES = %w[read installed attested].freeze

  belongs_to :unit

  enum :source, SOURCES.index_by(&:itself)
  enum :variant, Unit.variants, validate: { allow_nil: true }
  enum :track, Unit::TRACKS.index_by(&:itself), prefix: true, validate: { allow_nil: true }
  enum :bootloader, %w[production development].index_by(&:itself), prefix: true, validate: { allow_nil: true }

  scope :newest_first, -> { order(created_at: :desc, id: :desc) }

  validates :version, format: { with: Activation::VERSION }
  validates :release, inclusion: { in: [ true, false ] }

  def continued_by?(version:, release:, source:, variant: nil)
    if self.version == version && self.release == release
      if variant.nil?
        self.variant.nil? || !outranks?(source)
      else
        self.variant.nil? || self.variant == variant
      end
    end
  end

  def precedes?(at) = created_at <= at && (read_at.nil? || read_at <= at)

  def continue(source:, variant: nil, at: Time.current, track: nil, bootloader: nil, **install)
    self.variant ||= variant unless outranked_by?(source)
    self.source = source if outranks?(source)
    assign_attributes({ track:, bootloader: }.compact.merge(read_at: at)) if source == "read" && (read_at.nil? || read_at <= at)
    assign_attributes(install.compact)
    self.updated_at = [ updated_at, at ].max
    save!
    self
  end

  private
    def outranks?(other) = SOURCES.index(other) > SOURCES.index(source)

    def outranked_by?(other) = SOURCES.index(other) < SOURCES.index(source)
end
