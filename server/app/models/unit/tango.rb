class Unit::Tango
  attr_reader :go, :bravo

  def self.all
    pinned = Unit.pinned.order(:id).to_a
    partners = Unit.where(product: Unit::Pairing::PARTNERS.keys, bluetooth_tag: pinned.map(&:paired_tag)).to_a
    pinned.map { new(it, it.partner_among(partners)) }.select(&:standing?).uniq(&:tags)
  end

  def self.summary
    sides = all.map(&:read_sides).tally

    { count: sides.values.sum, read_on_both_sides: sides[2].to_i, read_on_one_side: sides[1].to_i, inferred: sides[0].to_i,
      gos: Unit.go.count, bravos: Unit.bravo.count }
  end

  def initialize(claimant, partner)
    @claimant, @partner = claimant, partner
    @go, @bravo = claimant.go? ? [ claimant, partner ] : [ partner, claimant ]
  end

  def tags = claimant.go? ? [ claimant.bluetooth_tag, claimant.paired_tag ] : [ claimant.paired_tag, claimant.bluetooth_tag ]

  def both_sides? = partner&.paired_tag == claimant.bluetooth_tag

  def read_sides = [ claimant.pairing_read?, both_sides? && partner.pairing_read? ].count(true)

  def inferred? = read_sides.zero?

  def standing?
    both_sides? || partner.nil? || partner.pairing_source.nil? || partner.pairing_seen_at < claimant.pairing_seen_at
  end

  private
    attr_reader :claimant, :partner
end
