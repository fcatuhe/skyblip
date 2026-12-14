module Unit::Pairing
  extend ActiveSupport::Concern

  PARTNERS = { "go" => "bravo", "bravo" => "go" }.freeze

  included do
    enum :pairing_source, %w[read inferred].index_by(&:itself), prefix: :pairing, validate: { allow_nil: true }

    scope :pinned, -> { where(product: PARTNERS.keys).where.not(paired_tag: nil) }
  end

  def record_pairing(tag, source:, at:)
    if pairing_replaced_by?(source, at)
      update_columns(paired_tag: tag, pairing_source: source, pairing_seen_at: at)
    end
  end

  def partner = (partner_among(Unit.where(product: PARTNERS[product], bluetooth_tag: paired_tag)) if paired_tag)

  def partner_among(units)
    candidates = units.select { it.product == PARTNERS[product] && it.bluetooth_tag == paired_tag }
    candidates.find { it.paired_tag == bluetooth_tag } || (candidates.first if candidates.one?)
  end

  private
    def pairing_replaced_by?(source, at)
      if pairing_source.nil? || (source == "read" && pairing_inferred?)
        true
      else
        source == pairing_source && at >= pairing_seen_at
      end
    end
end
