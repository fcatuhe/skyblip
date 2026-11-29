class Activation::Cap < ApplicationRecord
  LIMITS = %w[new_units_per_day new_units_per_network_per_day reported_units_per_day reported_units_per_network_per_day]

  validates *LIMITS, numericality: { only_integer: true, greater_than: 0 }

  after_update_commit :notify_changes

  def self.current = order(:id).first_or_create!

  private
    def notify_changes
      saved_changes.slice(*LIMITS).each do |limit, (from, to)|
        Rails.event.notify "activation_cap.changed", limit:, from:, to:, by_id: Current.user&.id
      end
    end
end
