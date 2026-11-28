class Unit::Key < ApplicationRecord
  belongs_to :unit

  enum :status, %w[active pending revoked].index_by(&:itself)

  scope :shared, -> { where(public_key: Unit::Key.group(:public_key).having(arel_table[:unit_id].count(true).gt(1)).select(:public_key)) }

  validates :public_key, format: { with: Activation::PUBLIC_KEY }

  def other_units = Unit.where(id: Unit::Key.where(public_key:).where.not(unit_id:).select(:unit_id)).order(:serial)

  def promote
    with_lock do
      if pending?
        unit.keys.active.each(&:revoked!)
        active!.tap { Rails.event.notify "unit_key.promoted", unit_id:, device: unit.slug, by_id: Current.user&.id }
      end
    end
  end

  def revoke
    with_lock do
      if active?
        revoked!.tap { Rails.event.notify "unit_key.revoked", unit_id:, device: unit.slug, by_id: Current.user&.id }
      end
    end
  end
end
