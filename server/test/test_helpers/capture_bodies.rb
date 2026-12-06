module CaptureBodies
  def capture_body(session: 1785628800, records: 2, profile: "power_run", note_type: "session", firmware_build: 1702, screen_test: nil)
    lines = [
      { type: note_type, log: "diagnostics", session:, records:, closed: true, truncated: false },
      { log: "diagnostics", session:, type: "boot", firmware_major: 0, firmware_minor: 4, firmware_revision: 1,
        firmware_build:, profile: },
      { log: "diagnostics", session:, type: "power", percent: 80 }
    ]
    lines << { log: "diagnostics", session:, type: "screen_test", **screen_test } if screen_test
    ActiveSupport::Gzip.compress(lines.map { "#{it.to_json}\n" }.join)
  end
end
