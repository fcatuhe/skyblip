module Unit::Beta
  extend ActiveSupport::Concern

  class_methods do
    def in_beta?(slug) = with_slug(slug).exists?(beta: true)
  end

  def enroll_in_beta = choose_beta(true)
  def withdraw_from_beta = choose_beta(false)

  private
    def choose_beta(beta)
      update_column(:beta, beta)
      Rails.event.notify "unit.beta_chosen", unit_id: id, device: slug, beta:, by_id: Current.user&.id
    end
end
