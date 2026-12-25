require "fileutils"
require "net/http"
require "securerandom"

class Skypost::NotTrackedList
  InvalidSource = Class.new(StandardError)
  Unavailable = Class.new(StandardError)

  MAGIC = "SKPN".b.freeze
  VERSION = 1
  HEADER_BYTES = 16
  SIGNATURE_BYTES = 64
  MAX_ENTRIES = 2048
  SOURCE_URL = "https://ddb.glidernet.org/download/".freeze
  ALLOWED_HOSTS = %w[ddb.glidernet.org].freeze
  MAX_SOURCE_BYTES = 16 * 1024 * 1024
  DEVICE_TYPES = { "I" => 5, "F" => 6, "O" => 7 }.freeze
  ADDRESS = /\A\h{6}\z/
  HTML = /\A\s*<(?:!doctype|html|head|body|\?xml)/i

  def self.current
    path = storage_path
    if path.file?
      from_binary(File.binread(path))
    end
  rescue InvalidSource => error
    Rails.logger.warn "skyPost: ignoring unreadable stored not-tracked list: #{error.message}"
    nil
  end

  def self.refresh(url: SOURCE_URL, server_key: Identity::ServerKey.current, generated_at: Time.current)
    previous = current
    csv = fetch(URI(url))
    list = build(csv, generated_at:, server_key:, previous_count: previous&.count)
    store(list.binary)
    list
  end

  def self.build(csv, generated_at: Time.current, server_key: Identity::ServerKey.current, previous_count: nil)
    entries = parse_csv(csv)
    if previous_count && previous_count.positive? && entries.size * 2 < previous_count
      raise InvalidSource, "OGN DDB not-tracked count dropped from #{previous_count} to #{entries.size}"
    end

    timestamp = generated_at.to_i
    payload = [ MAGIC, VERSION, 0, 0, 0, timestamp, entries.size, 0, 0 ].pack("a4C4VvC2") + entries.pack("V*")
    signature = [ server_key.signature_for(payload) ].pack("H*")
    new(binary: payload + signature, generated_at: Time.at(timestamp).utc, entries:)
  end

  def self.parse_csv(csv)
    text = csv.to_s.encode(Encoding::UTF_8, invalid: :replace, undef: :replace)
    raise InvalidSource, "OGN DDB response is blank" if text.strip.empty?
    raise InvalidSource, "OGN DDB response is HTML" if HTML.match?(text) || text.lstrip.start_with?("<")

    lines = text.each_line.map(&:strip).reject(&:empty?)
    columns = parse_header(lines.shift)
    type_index = columns.index("DEVICE_TYPE")
    id_index = columns.index("DEVICE_ID")
    tracked_index = columns.index("TRACKED")
    if type_index.nil? || id_index.nil? || tracked_index.nil?
      raise InvalidSource, "OGN DDB header is missing required columns"
    end

    required_columns = [ type_index, id_index, tracked_index ].max + 1
    entries = []
    data_rows = 0

    lines.each do |line|
      next if line.start_with?("#")

      fields = parse_row(line, required_columns)
      device_type = clean_field(fields[type_index])
      device_id = clean_field(fields[id_index])
      tracked = clean_field(fields[tracked_index])

      unless device_type.match?(/\A[A-Z]\z/) && device_id.match?(ADDRESS) && (tracked == "Y" || tracked == "N")
        raise InvalidSource, "OGN DDB contains a malformed row"
      end

      data_rows += 1
      if tracked == "N" && (amt = DEVICE_TYPES[device_type])
        entries << (((amt & 0x3F) << 24) | (device_id.hex & 0xFFFFFF))
      end
    end

    raise InvalidSource, "OGN DDB contains no device rows" if data_rows.zero?

    sorted = entries.uniq.sort
    if sorted.size > MAX_ENTRIES
      Rails.logger.warn "skyPost: OGN not-tracked list has #{sorted.size} entries, truncating to #{MAX_ENTRIES}"
      sorted = sorted.first(MAX_ENTRIES)
    end
    sorted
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

  def self.parse_header(line)
    raise InvalidSource, "OGN DDB header is missing" if line.blank?

    cleaned = line.sub(/\A#+/, "").strip
    parse_fields(cleaned).map { |column| clean_field(column).upcase }
  end
  private_class_method :parse_header

  def self.parse_row(line, required_columns)
    fields = parse_fields(line)
    raise InvalidSource, "OGN DDB row has too few columns" if fields.size < required_columns

    fields
  end
  private_class_method :parse_row

  def self.parse_fields(line)
    if line.start_with?("'") && line.end_with?("'")
      line.delete_prefix("'").delete_suffix("'").split(/',\s*'/, -1)
    else
      parse_quoted_line(line)
    end
  end
  private_class_method :parse_fields

  def self.parse_quoted_line(line)
    fields = []
    current = +""
    in_quotes = false
    index = 0
    while index < line.length
      char = line[index]
      if in_quotes
        if char == '"'
          if line[index + 1] == '"'
            current << '"'
            index += 1
          else
            in_quotes = false
          end
        else
          current << char
        end
      elsif char == '"' && current.empty?
        in_quotes = true
      elsif char == ","
        fields << current
        current = +""
      else
        current << char
      end
      index += 1
    end
    raise InvalidSource, "OGN DDB row has unterminated quote" if in_quotes

    fields << current
  end
  private_class_method :parse_quoted_line

  def self.clean_field(value)
    value.to_s.strip.gsub(/\A['"]|['"]\z/, "").strip
  end
  private_class_method :clean_field

  def self.fetch(uri, redirects: 3)
    unless uri.scheme == "https" && ALLOWED_HOSTS.include?(uri.host) && uri.userinfo.nil?
      raise Unavailable, "Unexpected OGN DDB destination"
    end

    response = Net::HTTP.start(uri.host, uri.port, use_ssl: true, open_timeout: 5, read_timeout: 20, write_timeout: 5) do |http|
      request = Net::HTTP::Get.new(uri)
      request["User-Agent"] = "skyblip-server"
      http.request(request) do |reply|
        body = +"".b
        reply.read_body do |chunk|
          body << chunk
          raise Unavailable, "OGN DDB response exceeds size limit" if body.bytesize > MAX_SOURCE_BYTES
        end
        reply.body = body
      end
    end

    case response
    when Net::HTTPSuccess
      response.body
    when Net::HTTPRedirection
      raise Unavailable, "Too many OGN DDB redirects" unless redirects.positive?

      location = response["location"]
      raise Unavailable, "OGN DDB redirect without a location" unless location

      fetch(URI.join(uri, location), redirects: redirects - 1)
    else
      raise Unavailable, "OGN DDB returned HTTP #{response.code}"
    end
  rescue Timeout::Error, SocketError, IOError, SystemCallError, OpenSSL::SSL::SSLError, URI::InvalidURIError,
         Net::HTTPBadResponse, Net::ProtocolError => error
    raise Unavailable, "OGN DDB request failed: #{error.class}"
  end
  private_class_method :fetch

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
