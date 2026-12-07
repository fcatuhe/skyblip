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
      lines = body_lines
      run = lines.reverse.find { it in { type: "screen_test" } }
      self.screen_outcome, self.screen_reached = run.values_at(:outcome, :step) if run
      self.refresh_times = refresh_times_in(lines)
    end

    def refresh_times_in(lines)
      timed = lines.select { it in { type: "panel_load", temperature_dc: Integer, lut_mode: 1 | 2, refresh_ms: Integer } }
      timed.each_with_object({}) do |load, times|
        (times[temperature_label(load)] ||= {})["mode#{load[:lut_mode]}"] = load[:refresh_ms]
      end.presence
    end

    def temperature_label(load)
      celsius = load[:temperature_dc] / 10.0
      load[:sensed] ? format("sensed %.1f C", celsius) : format("%g C", celsius)
    end
end
