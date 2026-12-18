module Capture::Contents
  extend ActiveSupport::Concern

  HEAD_LINES = 4
  LINE_BYTES = 2.kilobytes
  VERSION_BITS = { firmware_major: 8, firmware_minor: 8, firmware_revision: 16, firmware_build: 32 }

  class InflatedTooLarge < StandardError; end

  private
    def reads_as_a_session
      note, *rest = head_lines
      if session_note?(note)
        self.session = note[:session]
        self.records = note[:records]
        boot = rest.find { it in { type: "boot" } }
        self.firmware = firmware_of(boot) if boot
        errors.add(:profile, :inconsistent) if boot&.dig(:profile) && boot[:profile] != profile
      else
        errors.add(:body, :not_a_session)
      end
    end

    def head_lines
      return [] if body.to_s.bytesize > Capture::MAX_BYTES

      reader = Zlib::GzipReader.new(StringIO.new(body.to_s))
      Array.new(HEAD_LINES) { reader.gets("\n", LINE_BYTES) }.compact.map { JSON.parse(it, symbolize_names: true) }
    rescue Zlib::Error, JSON::ParserError
      []
    ensure
      reader&.close
    end

    def each_body_line(max_bytes:, max_lines:)
      return false if body.to_s.bytesize > Capture::MAX_BYTES

      reader = Zlib::GzipReader.new(StringIO.new(body.to_s))
      bytes_read = 0
      lines_read = 0

      while (raw = reader.gets("\n", LINE_BYTES))
        bytes_read += raw.bytesize
        lines_read += 1
        raise InflatedTooLarge if bytes_read > max_bytes || lines_read > max_lines

        yield JSON.parse(raw, symbolize_names: true)
      end

      true
    rescue Zlib::Error, JSON::ParserError
      false
    ensure
      reader&.close
    end

    def session_note?(note)
      (note in { type: "session", log: "diagnostics" }) && unsigned?(note[:session], 32) && unsigned?(note[:records], 32)
    end

    def firmware_of(boot)
      if VERSION_BITS.all? { |field, bits| unsigned?(boot[field], bits) }
        major, minor, revision, build = boot.values_at(*VERSION_BITS.keys)
        "#{major}.#{minor}.#{revision}+#{build}"
      end
    end

    def unsigned?(value, bits) = value.is_a?(Integer) && value.between?(0, 2**bits - 1)
end
