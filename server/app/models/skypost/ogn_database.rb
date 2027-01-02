class Skypost::OgnDatabase
  InvalidSource = Class.new(StandardError)
  Unavailable = Class.new(StandardError)

  SOURCE_URL = "https://ddb.glidernet.org/download/".freeze
  ALLOWED_HOSTS = %w[ddb.glidernet.org].freeze
  MAX_SOURCE_BYTES = 16 * 1024 * 1024
  DEVICE_TYPES = { "I" => 5, "F" => 6, "O" => 7 }.freeze
  ADDRESS = /\A\h{6}\z/
  CALLSIGN = /\A[A-Z0-9-]{1,8}\z/
  HTML = /\A\s*<(?:!doctype|html|head|body|\?xml)/i

  def self.fetch_not_tracked(url: SOURCE_URL)
    fetch_all(url:).fetch(:not_tracked)
  end

  def self.fetch_all(url: SOURCE_URL)
    parse_all(fetch(URI(url)))
  end

  def self.parse(csv)
    parse_all(csv).fetch(:not_tracked)
  end

  def self.parse_all(csv)
    text = csv.to_s.encode(Encoding::UTF_8, invalid: :replace, undef: :replace)
    raise InvalidSource, "OGN DDB response is blank" if text.strip.empty?
    raise InvalidSource, "OGN DDB response is HTML" if HTML.match?(text) || text.lstrip.start_with?("<")

    lines = text.each_line.map(&:strip).reject(&:empty?)
    columns = parse_header(lines.shift)
    type_index = columns.index("DEVICE_TYPE")
    id_index = columns.index("DEVICE_ID")
    registration_index = columns.index("REGISTRATION")
    tracked_index = columns.index("TRACKED")
    identified_index = columns.index("IDENTIFIED")
    if type_index.nil? || id_index.nil? || tracked_index.nil?
      raise InvalidSource, "OGN DDB header is missing required columns"
    end

    required_columns = [ type_index, id_index, tracked_index, registration_index, identified_index ].compact.max + 1
    entries = []
    identities = {}
    data_rows = 0

    lines.each do |line|
      next if line.start_with?("#")

      fields = parse_row(line, required_columns)
      device_type = clean_field(fields[type_index])
      device_id = clean_field(fields[id_index])
      tracked = clean_field(fields[tracked_index])
      identified = identified_index ? clean_field(fields[identified_index]) : "N"
      registration = registration_index ? clean_field(fields[registration_index]).upcase : ""

      unless device_type.match?(/\A[A-Z]\z/) && device_id.match?(ADDRESS) && (tracked == "Y" || tracked == "N")
        raise InvalidSource, "OGN DDB contains a malformed row"
      end

      data_rows += 1
      amt = DEVICE_TYPES[device_type]
      next unless amt

      packed = ((amt & 0x3F) << 24) | (device_id.hex & 0xFFFFFF)
      if tracked == "N"
        entries << packed
        identities.delete(packed)
      elsif identified == "Y" && CALLSIGN.match?(registration)
        identities[packed] = registration
      end
    end

    raise InvalidSource, "OGN DDB contains no device rows" if data_rows.zero?

    not_tracked = entries.uniq.sort
    not_tracked.each { |packed| identities.delete(packed) }
    {
      not_tracked:,
      identities: identities.sort_by(&:first)
    }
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
    rest = line
    loop do
      if rest.start_with?('"')
        match = rest.match(/\A"((?:[^"]|"")*)"(?=,|\z)/)
        raise InvalidSource, "OGN DDB row has unterminated quote" unless match

        fields << match[1].gsub('""', '"')
        rest = rest.byteslice(match[0].bytesize..)
        return fields if rest.empty?

        rest = rest.delete_prefix(",")
      else
        value, rest = rest.split(",", 2)
        fields << value
        return fields unless rest
      end
      return fields << "" if rest.empty?
    end
  end
  private_class_method :parse_quoted_line

  def self.clean_field(value)
    value.to_s.strip.gsub(/\A['"]|['"]\z/, "").strip
  end
  private_class_method :clean_field

  def self.fetch(uri)
    response = HttpsRequest.get(uri, allowed_hosts: ALLOWED_HOSTS, max_bytes: MAX_SOURCE_BYTES,
      error_class: Unavailable, label: "OGN DDB", headers: { "User-Agent" => "skyblip-server" }, redirects: 3)

    if response.is_a?(Net::HTTPSuccess)
      response.body
    else
      raise Unavailable, "OGN DDB returned HTTP #{response.code}"
    end
  end
  private_class_method :fetch
end
