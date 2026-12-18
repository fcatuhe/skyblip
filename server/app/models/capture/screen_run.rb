module Capture::ScreenRun
  extend ActiveSupport::Concern

  SCREEN_OUTCOMES = %w[finished alarm airborne prompt refresh_held stopped parked]
  SCREEN_STEPS = %w[electrical stock held split vcom lilygo reink reink5 lilygo_fast rested]
  PLAYLIST_6 = %w[stock held split lilygo lilygo_fast rested]
  LEGACY_PLAYLIST = %w[stock held split vcom lilygo reink reink5]
  NEW_ONLY_STEPS = %w[lilygo_fast rested]
  MAX_SCREEN_BYTES = 512.kilobytes
  MAX_SCREEN_LINES = 2_000

  included do
    before_validation :read_screen_run, on: :create, if: :screen_profile?
    validate :screen_body_within_bounds, on: :create, if: :screen_profile?
    validates :screen_outcome, inclusion: { in: SCREEN_OUTCOMES }, allow_nil: true
    validates :screen_reached, inclusion: { in: SCREEN_STEPS }, allow_nil: true
  end

  def screen_ways_shown
    recorded, variants_count = recorded_screen_ways
    if recorded.any? && recorded.size >= variants_count.to_i
      if Capture::Scores::SCREEN_VARIANTS.include?(screen_reached) && !recorded.include?(screen_reached)
        recorded + [ screen_reached ]
      else
        recorded
      end
    elsif screen_reached.nil?
      Capture::Scores::SCREEN_VARIANTS
    elsif screen_reached == "electrical"
      []
    elsif (index = PLAYLIST_6.index(screen_reached)) && (NEW_ONLY_STEPS.include?(screen_reached) || (recorded & NEW_ONLY_STEPS).any?)
      PLAYLIST_6.take(index + 1)
    elsif (index = LEGACY_PLAYLIST.index(screen_reached))
      LEGACY_PLAYLIST.take(index + 1)
    else
      []
    end
  end

  private
    def read_screen_run
      @screen_body_too_large = false
      @screen_ways_recorded = []
      @screen_variants_count = nil
      last_run = nil
      times = {}
      variants = []

      complete = each_body_line(max_bytes: MAX_SCREEN_BYTES, max_lines: MAX_SCREEN_LINES) do |line|
        if line in { type: "screen_test" }
          last_run = line
        elsif line in { type: "panel_load", temperature_dc: Integer, lut_mode: 1 | 2, refresh_ms: Integer }
          (times[temperature_label(line)] ||= {})["mode#{line[:lut_mode]}"] = line[:refresh_ms]
        elsif line in { type: "panel_variant", variant: String => variant }
          variants << variant if Capture::Scores::SCREEN_VARIANTS.include?(variant) && !variants.include?(variant)
        end
      end

      return unless complete

      if last_run
        self.screen_outcome, self.screen_reached = last_run.values_at(:outcome, :step)
        @screen_variants_count = last_run[:variants] if last_run[:variants].is_a?(Integer)
      end
      self.refresh_times = times.presence
      @screen_ways_recorded = variants
    rescue Capture::Contents::InflatedTooLarge
      @screen_body_too_large = true
    end

    def recorded_screen_ways
      return [ @screen_ways_recorded, @screen_variants_count ] unless @screen_ways_recorded.nil?
      return [ [], nil ] unless has_attribute?(:body) && body.present?

      variants = []
      last_run = nil
      complete = each_body_line(max_bytes: MAX_SCREEN_BYTES, max_lines: MAX_SCREEN_LINES) do |line|
        if line in { type: "screen_test" }
          last_run = line
        elsif line in { type: "panel_variant", variant: String => variant }
          variants << variant if Capture::Scores::SCREEN_VARIANTS.include?(variant) && !variants.include?(variant)
        end
      end
      @screen_ways_recorded = complete ? variants : []
      @screen_variants_count = complete && last_run&.dig(:variants).is_a?(Integer) ? last_run[:variants] : nil
      [ @screen_ways_recorded, @screen_variants_count ]
    rescue Capture::Contents::InflatedTooLarge
      @screen_ways_recorded = []
      @screen_variants_count = nil
      [ @screen_ways_recorded, @screen_variants_count ]
    end

    def screen_body_within_bounds
      errors.add(:body, :too_large) if @screen_body_too_large
    end

    def temperature_label(load)
      celsius = load[:temperature_dc] / 10.0
      load[:sensed] ? format("sensed %.1f C", celsius) : format("%g C", celsius)
    end
end
