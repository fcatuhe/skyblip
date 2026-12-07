module Capture::ScreenRun
  extend ActiveSupport::Concern

  SCREEN_OUTCOMES = %w[finished alarm airborne prompt refresh_held stopped parked]
  SCREEN_STEPS = %w[electrical stock held split vcom lilygo reink reink5]

  included do
    before_validation :read_screen_run, on: :create, if: :screen_profile?
    validates :screen_outcome, inclusion: { in: SCREEN_OUTCOMES }, allow_nil: true
    validates :screen_reached, inclusion: { in: SCREEN_STEPS }, allow_nil: true
  end

  def screen_ways_shown
    if screen_reached
      SCREEN_STEPS.drop(1).take(SCREEN_STEPS.index(screen_reached).to_i)
    else
      Capture::Scores::SCREEN_VARIANTS
    end
  end

  private
    def read_screen_run
      run = body_lines.reverse.find { it in { type: "screen_test" } }
      self.screen_outcome, self.screen_reached = run.values_at(:outcome, :step) if run
    end
end
