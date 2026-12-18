module Capture::ScreenRun
  extend ActiveSupport::Concern

  SCREEN_OUTCOMES = %w[finished alarm airborne prompt refresh_held stopped parked]
  SCREEN_STEPS = %w[electrical stock held split vcom lilygo reink reink5]
  MAX_SCREEN_BYTES = 512.kilobytes
  MAX_SCREEN_LINES = 2_000

  included do
    before_validation :read_screen_run, on: :create, if: :screen_profile?
    validate :screen_body_within_bounds, on: :create, if: :screen_profile?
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
      @screen_body_too_large = false
      last_run = nil
      times = {}

      complete = each_body_line(max_bytes: MAX_SCREEN_BYTES, max_lines: MAX_SCREEN_LINES) do |line|
        if line in { type: "screen_test" }
          last_run = line
        elsif line in { type: "panel_load", temperature_dc: Integer, lut_mode: 1 | 2, refresh_ms: Integer }
          (times[temperature_label(line)] ||= {})["mode#{line[:lut_mode]}"] = line[:refresh_ms]
        end
      end

      return unless complete

      self.screen_outcome, self.screen_reached = last_run.values_at(:outcome, :step) if last_run
      self.refresh_times = times.presence
    rescue Capture::Contents::InflatedTooLarge
      @screen_body_too_large = true
    end

    def screen_body_within_bounds
      errors.add(:body, :too_large) if @screen_body_too_large
    end

    def temperature_label(load)
      celsius = load[:temperature_dc] / 10.0
      load[:sensed] ? format("sensed %.1f C", celsius) : format("%g C", celsius)
    end
end
