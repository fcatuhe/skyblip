module Capture::Scores
  extend ActiveSupport::Concern

  SCREEN_VARIANTS = %w[stock held split vcom lilygo]
  SCREEN_SCORES = %w[black grey gone]

  included do
    validate :scores_name_screen_variants
  end

  private
    def scores_name_screen_variants
      if scores && !screen_profile?
        errors.add(:scores, :screen_only)
      elsif scores && !scored_screen_variants?
        errors.add(:scores, :invalid)
      end
    end

    def scored_screen_variants?
      scores.is_a?(Hash) && scores.all? { |variant, score| SCREEN_VARIANTS.include?(variant) && SCREEN_SCORES.include?(score) }
    end
end
