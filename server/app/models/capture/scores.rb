module Capture::Scores
  extend ActiveSupport::Concern

  SCREEN_VARIANTS = %w[stock held split vcom lilygo reink reink5 lilygo_fast rested]
  SCREEN_SCORES = %w[black grey gone]
  SCREEN_ANSWERS = { "first" => %w[black grey gradient faint], "trend" => %w[darker same lighter],
                     "numbers" => %w[same greyer missing], "white" => %w[clean grey patterned],
                     "reference" => %w[same lighter darker] }
  SCREEN_QUESTIONS = [ *SCREEN_ANSWERS.keys, "note" ]
  NOTE_LENGTH = 500

  included do
    normalizes :observations, with: ->(observations) { Capture::Scores.with_single_line_breaks(observations) }
    validate :scores_name_screen_variants, :observations_answer_screen_questions
    after_update_commit :announce_answers, if: -> { saved_change_to_scores? || saved_change_to_observations? }
  end

  def self.with_single_line_breaks(observations)
    if observations.is_a?(Hash)
      observations.transform_values do |seen|
        seen.is_a?(Hash) && seen["note"].is_a?(String) ? seen.merge("note" => seen["note"].gsub("\r\n", "\n")) : seen
      end
    else
      observations
    end
  end

  def answer(scores:, observations:)
    update({ scores:, observations: }.compact)
  end

  private
    def announce_answers
      Rails.event.notify "capture.answered", device:, capture_id: id, scores:, observations:
    end

    def scores_name_screen_variants
      if scores && !screen_profile?
        errors.add(:scores, :screen_only)
      elsif scores && !scored_screen_variants?
        errors.add(:scores, :invalid)
      end
    end

    def scored_screen_variants?
      scores.is_a?(Hash) && scores.all? { |variant, score| screen_ways_shown.include?(variant) && SCREEN_SCORES.include?(score) }
    end

    def observations_answer_screen_questions
      if observations && !screen_profile?
        errors.add(:observations, :screen_only)
      elsif observations && !observed_screen_variants?
        errors.add(:observations, :invalid)
      end
    end

    def observed_screen_variants?
      observations.is_a?(Hash) && observations.all? { |variant, seen| screen_ways_shown.include?(variant) && answers_screen_questions?(seen) }
    end

    def answers_screen_questions?(seen)
      seen.is_a?(Hash) && seen.all? do |question, answer|
        if question == "note"
          answer.is_a?(String) && answer.length <= NOTE_LENGTH
        else
          SCREEN_ANSWERS.fetch(question, []).include?(answer)
        end
      end
    end
end
