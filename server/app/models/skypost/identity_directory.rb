require "fileutils"
require "securerandom"

class Skypost::IdentityDirectory
  InvalidSource = Skypost::OgnDatabase::InvalidSource

  MAGIC = "SKPI".b.freeze
  VERSION = 1
  HEADER_BYTES = 16
  RECORD_BYTES = 12
  CALLSIGN_BYTES = 8
  MAX_ENTRIES = 100_000
  MAX_LOOKUP_IDS = 16

  CACHE_LOCK = Mutex.new

  def self.current
    path = storage_path
    stat = File.stat(path)
    return nil unless stat.file?

    key = [ path.to_s, stat.mtime, stat.size, stat.ino ]
    CACHE_LOCK.synchronize do
      if @cached_key == key
        return @cached_directory
      end
    end

    directory = from_binary(File.binread(path))
    CACHE_LOCK.synchronize do
      @cached_key = key
      @cached_directory = directory
    end
  rescue Errno::ENOENT
    CACHE_LOCK.synchronize do
      if @cached_key&.first == path.to_s
        @cached_key = nil
        @cached_directory = nil
      end
    end
    nil
  rescue InvalidSource => error
    Rails.logger.warn "skyPost: ignoring unreadable stored identity directory: #{error.message}"
    nil
  end

  def self.build(identities, generated_at: Time.current)
    timestamp = generated_at.to_i
    records = identities.sort_by(&:first).first(MAX_ENTRIES).map do |packed_id, callsign|
      [ packed_id, callsign.b.ljust(CALLSIGN_BYTES, "\x00".b).byteslice(0, CALLSIGN_BYTES) ].pack("Va8")
    end
    header = [ MAGIC, VERSION, 0, 0, 0, timestamp, records.size ].pack("a4C4VV")
    new(binary: header + records.join, generated_at: Time.at(timestamp).utc, count: records.size)
  end

  def self.from_binary(bytes)
    data = bytes.to_s.b
    raise InvalidSource, "SKPI payload too short" if data.bytesize < HEADER_BYTES

    magic, version, pad1, pad2, pad3, timestamp, count = data.byteslice(0, HEADER_BYTES).unpack("a4C4VV")
    unless magic == MAGIC && version == VERSION && pad1 == 0 && pad2 == 0 && pad3 == 0 && count <= MAX_ENTRIES
      raise InvalidSource, "SKPI header is invalid"
    end

    expected_bytes = HEADER_BYTES + RECORD_BYTES * count
    raise InvalidSource, "SKPI byte length mismatch" unless data.bytesize == expected_bytes

    new(binary: data, generated_at: Time.at(timestamp).utc, count:)
  end

  def self.storage_path
    Pathname.new(Rails.configuration.x.skypost_identity_directory)
  end

  def self.store(bytes)
    path = storage_path
    FileUtils.mkdir_p(path.dirname)
    temp = path.dirname.join(".#{path.basename}.#{Process.pid}.#{SecureRandom.hex(4)}.tmp")
    File.binwrite(temp, bytes)
    File.rename(temp, path)
  ensure
    File.delete(temp) if temp && File.exist?(temp)
  end

  attr_reader :binary, :generated_at, :count

  def initialize(binary:, generated_at:, count:)
    @binary = binary
    @generated_at = generated_at
    @count = count
  end

  def lookup(packed_ids)
    results = {}
    packed_ids.first(MAX_LOOKUP_IDS).each do |packed_id|
      callsign = find_callsign(packed_id)
      if callsign
        results[format("%08X", packed_id)] = callsign
      end
    end
    results
  end

  private
    def find_callsign(target)
      low = 0
      high = count - 1
      while low <= high
        mid = (low + high) / 2
        offset = HEADER_BYTES + mid * RECORD_BYTES
        id = binary.byteslice(offset, 4).unpack1("V")
        if id == target
          return binary.byteslice(offset + 4, CALLSIGN_BYTES).delete("\x00".b).force_encoding(Encoding::UTF_8)
        elsif id < target
          low = mid + 1
        else
          high = mid - 1
        end
      end
      nil
    end
end
