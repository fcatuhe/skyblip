module CaptureBodies
  def capture_body(session: 1785628800, records: 2, profile: "power_run", note_type: "session", firmware_build: 1702, screen_test: nil, panel_loads: [], panel_variants: [])
    lines = [
      { type: note_type, log: "diagnostics", session:, records:, closed: true, truncated: false },
      { log: "diagnostics", session:, type: "boot", firmware_major: 0, firmware_minor: 4, firmware_revision: 1,
        firmware_build:, profile: },
      { log: "diagnostics", session:, type: "power", percent: 80 }
    ]
    lines.concat(panel_loads.map { { log: "diagnostics", session:, type: "panel_load", **it } })
    lines.concat(panel_variants.map { |variant| variant.is_a?(Hash) ? { log: "diagnostics", session:, type: "panel_variant", **variant } : { log: "diagnostics", session:, type: "panel_variant", variant:, completed: true } })
    lines << { log: "diagnostics", session:, type: "screen_test", **screen_test } if screen_test
    ActiveSupport::Gzip.compress(lines.map { "#{it.to_json}\n" }.join)
  end

  def timed_panel_loads
    [ { temperature_dc: -100, lut_mode: 2, sensed: false, refresh_ms: 520 }, { temperature_dc: -100, lut_mode: 1, sensed: false, refresh_ms: 3810 },
      { temperature_dc: 500, lut_mode: 2, sensed: false, refresh_ms: 500 }, { temperature_dc: 500, lut_mode: 1, sensed: false, refresh_ms: 2600 },
      { temperature_dc: 231, lut_mode: 2, sensed: true, refresh_ms: 500 }, { temperature_dc: 231, lut_mode: 1, sensed: true, refresh_ms: 2900 } ]
  end
end
