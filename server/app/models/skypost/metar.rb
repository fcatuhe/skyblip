require "net/http"

class Skypost::Metar
  Unavailable = Class.new(StandardError)

  Station = Data.define(:icao, :latitude, :longitude)
  Report = Data.define(:icao, :distance_km, :observed_at, :qnh_hpa, :raw) do
    def to_h
      {
        icao: icao,
        distance_km: distance_km,
        observed_utc_s: observed_at.to_i,
        qnh_hpa: qnh_hpa,
        raw: raw
      }
    end
  end

  SOURCE_BASE = "https://api.met.no/weatherapi/tafmetar/1.0/metar.txt".freeze
  ALLOWED_HOSTS = %w[api.met.no].freeze
  USER_AGENT = "skyblip/1.0 (https://skyblip.eu)".freeze
  STATIONS_PATH = Rails.root.join("config/skypost_metar_stations.tsv")
  MAX_DISTANCE_KM = 150.0
  MAX_CANDIDATES = 5
  MAX_AGE_SECONDS = 3 * 3600
  MAX_FUTURE_SECONDS = 600
  CACHE_TTL = 10.minutes
  QNH_RANGE = 850..1100
  DEADLINE = 10
  MAX_RESPONSE_BYTES = 256 * 1024
  EARTH_RADIUS_KM = 6371.0
  LINE_PATTERN = /(?:^|\s)([A-Z]{4})\s+(\d{2})(\d{2})(\d{2})Z\b/
  QNH_PATTERN = /\bQ(\d{4})\b/

  def self.stations
    @stations ||= File.readlines(STATIONS_PATH, chomp: true).filter_map do |line|
      icao, lat, lon = line.split("\t")
      if icao && lat && lon
        Station.new(icao:, latitude: lat.to_f, longitude: lon.to_f)
      end
    end
  end

  def self.nearest(latitude:, longitude:, limit: MAX_CANDIDATES, max_distance_km: MAX_DISTANCE_KM)
    stations.filter_map do |station|
      distance = distance_km(latitude, longitude, station.latitude, station.longitude)
      [ station, distance ] if distance <= max_distance_km
    end.sort_by(&:last).first(limit)
  end

  def self.for_position(latitude:, longitude:, now: Time.current, cache: Rails.cache)
    candidates = nearest(latitude:, longitude:)
    return nil if candidates.empty?

    cached = {}
    missing = []
    candidates.each do |station, _|
      entry = cache.read(cache_key(station.icao))
      if entry.nil?
        missing << station.icao
      else
        cached[station.icao] = entry
      end
    end

    if missing.any?
      fetched = parse_feed(fetch(missing), now:)
      missing.each do |icao|
        entry = fetched[icao] || :none
        cache.write(cache_key(icao), entry, expires_in: CACHE_TTL)
        cached[icao] = entry
      end
    end

    candidates.each do |station, distance|
      entry = cached[station.icao]
      next unless entry.is_a?(Hash)

      observed_at = Time.at(entry[:observed_utc_s]).utc
      age = now.utc - observed_at
      if age >= -MAX_FUTURE_SECONDS && age <= MAX_AGE_SECONDS && QNH_RANGE.cover?(entry[:qnh_hpa])
        return Report.new(
          icao: station.icao,
          distance_km: distance.round,
          observed_at:,
          qnh_hpa: entry[:qnh_hpa],
          raw: entry[:raw]
        )
      end
    end

    nil
  end

  def self.parse_feed(text, now: Time.current)
    reports = {}
    text.to_s.each_line do |raw_line|
      line = raw_line.strip.delete_suffix("=").strip
      next if line.empty?

      header = LINE_PATTERN.match(line)
      qnh_match = QNH_PATTERN.match(line)
      next unless header && qnh_match

      qnh_hpa = qnh_match[1].to_i
      next unless QNH_RANGE.cover?(qnh_hpa)

      observed_at = resolve_utc(header[2].to_i, header[3].to_i, header[4].to_i, now.utc)
      next unless observed_at

      reports[header[1]] = {
        observed_utc_s: observed_at.to_i,
        qnh_hpa:,
        raw: line
      }
    end
    reports
  end

  def self.cache_key(icao)
    "skypost/metar/#{icao}"
  end
  private_class_method :cache_key

  def self.resolve_utc(day, hour, minute, reference)
    return nil unless (1..31).cover?(day) && (0..23).cover?(hour) && (0..59).cover?(minute)

    candidates = [ -1, 0, 1 ].filter_map do |month_shift|
      base = reference.beginning_of_month.advance(months: month_shift)
      Time.utc(base.year, base.month, day, hour, minute, 0)
    rescue ArgumentError
      nil
    end
    candidates.min_by { |time| (time - reference).abs }
  end
  private_class_method :resolve_utc

  def self.distance_km(lat1, lon1, lat2, lon2)
    rad = Math::PI / 180.0
    dlat = (lat2 - lat1) * rad
    dlon = (lon2 - lon1) * rad
    a = Math.sin(dlat / 2.0)**2 +
      Math.cos(lat1 * rad) * Math.cos(lat2 * rad) * Math.sin(dlon / 2.0)**2
    2.0 * EARTH_RADIUS_KM * Math.atan2(Math.sqrt(a), Math.sqrt(1.0 - a))
  end
  private_class_method :distance_km

  def self.fetch(icaos)
    uri = URI("#{SOURCE_BASE}?icao=#{icaos.join(',')}")
    unless uri.scheme == "https" && ALLOWED_HOSTS.include?(uri.host) && uri.userinfo.nil?
      raise Unavailable, "Unexpected METAR destination"
    end

    response = Timeout.timeout(DEADLINE) do
      Net::HTTP.start(uri.host, uri.port, use_ssl: true, open_timeout: 5, read_timeout: 10, write_timeout: 5) do |http|
        request = Net::HTTP::Get.new(uri)
        request["User-Agent"] = USER_AGENT
        http.request(request) do |reply|
          body = +"".b
          reply.read_body do |chunk|
            body << chunk
            raise Unavailable, "METAR response exceeds size limit" if body.bytesize > MAX_RESPONSE_BYTES
          end
          reply.body = body
        end
      end
    end

    case response
    when Net::HTTPSuccess
      response.body.encode(Encoding::UTF_8, invalid: :replace, undef: :replace)
    else
      raise Unavailable, "METAR feed returned HTTP #{response.code}"
    end
  rescue Timeout::Error
    raise Unavailable, "METAR request did not finish within #{DEADLINE} seconds"
  rescue SocketError, IOError, SystemCallError, OpenSSL::SSL::SSLError, URI::InvalidURIError,
         Net::HTTPBadResponse, Net::ProtocolError => error
    raise Unavailable, "METAR request failed: #{error.class}"
  end
  private_class_method :fetch
end
