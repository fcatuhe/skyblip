require "fileutils"
require "securerandom"

class Skypost::NotTrackedList
  InvalidSource = Skypost::OgnDatabase::InvalidSource
  Unavailable = Skypost::OgnDatabase::Unavailable

  MAGIC = "SKPN".b.freeze
  VERSION = 1
  HEADER_BYTES = 16
  SIGNATURE_BYTES = 64
  MAX_ENTRIES = 2048
  SOURCE_URL = Skypost::OgnDatabase::SOURCE_URL

  CACHE_LOCK = Mutex.new

  def self.current
    path = storage_path
    stat = File.stat(path)
    return nil unless stat.file?

    key = [ path.to_s, stat.mtime, stat.size, stat.ino ]
    CACHE_LOCK.synchronize do
      if @cached_key == key
        return @cached_list
      end
    end

    list = from_binary(File.binread(path))
    CACHE_LOCK.synchronize do
      @cached_key = key
      @cached_list = list
    end
  rescue Errno::ENOENT
    CACHE_LOCK.synchronize do
      if @cached_key&.first == path.to_s
        @cached_key = nil
        @cached_list = nil
      end
    end
    nil
  rescue InvalidSource => error
    CACHE_LOCK.synchronize do
      if @cached_key&.first == path.to_s
        @cached_key = nil
        @cached_list = nil
      end
    end
    Rails.logger.warn "skyPost: ignoring unreadable stored not-tracked list: #{error.message}"
    nil
  end

  def self.refresh(url: SOURCE_URL, server_key: Identity::ServerKey.current, generated_at: Time.current)
    previous = current
    parsed = Skypost::OgnDatabase.fetch_all(url:)
    list = build_entries(parsed.fetch(:not_tracked), generated_at:, server_key:, previous_count: previous&.count)
    store(list.binary)
    directory = Skypost::IdentityDirectory.build(parsed.fetch(:identities), generated_at:)
    Skypost::IdentityDirectory.store(directory.binary)
    list
  end

  def self.build(csv, generated_at: Time.current, server_key: Identity::ServerKey.current, previous_count: nil)
    build_entries(parse_csv(csv), generated_at:, server_key:, previous_count:)
  end

  def self.parse_csv(csv)
    truncate(Skypost::OgnDatabase.parse(csv))
  end

  def self.from_binary(bytes)
    data = bytes.to_s.b
    raise InvalidSource, "SKPN payload too short" if data.bytesize < HEADER_BYTES + SIGNATURE_BYTES

    magic, version, pad1, pad2, pad3, timestamp, count, pad4, pad5 = data.byteslice(0, HEADER_BYTES).unpack("a4C4VvC2")
    unless magic == MAGIC && version == VERSION && pad1 == 0 && pad2 == 0 && pad3 == 0 && pad4 == 0 && pad5 == 0 && count <= MAX_ENTRIES
      raise InvalidSource, "SKPN header is invalid"
    end

    expected_bytes = HEADER_BYTES + 4 * count + SIGNATURE_BYTES
    raise InvalidSource, "SKPN byte length mismatch" unless data.bytesize == expected_bytes

    entries = data.byteslice(HEADER_BYTES, 4 * count).unpack("V*")
    unless entries.each_cons(2).all? { |left, right| left < right }
      raise InvalidSource, "SKPN entries are not strictly ascending"
    end

    new(binary: data, generated_at: Time.at(timestamp).utc, entries:)
  end

  def self.storage_path
    Pathname.new(Rails.configuration.x.skypost_not_tracked_list)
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

  def self.build_entries(entries, generated_at:, server_key:, previous_count:)
    bounded = truncate(entries)
    if previous_count && previous_count.positive? && bounded.size * 2 < previous_count
      raise InvalidSource, "OGN DDB not-tracked count dropped from #{previous_count} to #{bounded.size}"
    end

    timestamp = generated_at.to_i
    payload = [ MAGIC, VERSION, 0, 0, 0, timestamp, bounded.size, 0, 0 ].pack("a4C4VvC2") + bounded.pack("V*")
    signature = [ server_key.signature_for(payload) ].pack("H*")
    new(binary: payload + signature, generated_at: Time.at(timestamp).utc, entries: bounded)
  end
  private_class_method :build_entries

  def self.truncate(entries)
    if entries.size > MAX_ENTRIES
      Rails.logger.warn "skyPost: OGN not-tracked list has #{entries.size} entries, truncating to #{MAX_ENTRIES}"
      entries.first(MAX_ENTRIES)
    else
      entries
    end
  end
  private_class_method :truncate

  attr_reader :binary, :generated_at, :entries

  def initialize(binary:, generated_at:, entries:)
    @binary = binary
    @generated_at = generated_at
    @entries = entries
  end

  def count = entries.size

  def payload = binary.byteslice(0, binary.bytesize - SIGNATURE_BYTES)

  def signature = binary.byteslice(binary.bytesize - SIGNATURE_BYTES, SIGNATURE_BYTES)

  def verified_by?(public_key_hex)
    key = OpenSSL::PKey.new_raw_public_key("ED25519", [ public_key_hex ].pack("H*"))
    key.verify(nil, signature, payload)
  end
end
