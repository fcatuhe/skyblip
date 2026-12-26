require "net/http"

class Release
  Unavailable = Class.new(StandardError)
  NotFound = Class.new(StandardError)
  REPOSITORY = "fcatuhe/skyblip".freeze
  API_URL = "https://api.github.com/repos/#{REPOSITORY}/releases?per_page=100".freeze
  TAG = /\A(?:v\d+\.\d+\.\d+(?:[.+-][A-Za-z0-9.-]+)?|dev-\d+(?:-[A-Za-z0-9.-]+)?)\z/
  FIRMWARE = /\Askyblip-(go|bravo)-[A-Za-z0-9.+-]+(?:\.full)?\.signed\.bin\z/
  SKYPOST_FACTORY = /\Askypost-[A-Za-z0-9.+-]+\.factory\.bin\z/
  SKYPOST_FIRMWARE = /\Askypost-[A-Za-z0-9.+-]+(?:\.signed)?\.bin\z/
  FULL_FIRMWARE = /\.full\.signed\.bin\z/
  INSTALLER = /\Askyblip-(go|bravo)-[A-Za-z0-9.+-]+\.uf2\z/
  SIMULATOR_EMBED = "skyblip-simulator-embed.js".freeze
  SIMULATOR_RUNTIME = [ "skyblip-simulator.js", "skyblip-simulator.wasm", SIMULATOR_EMBED ].freeze
  SIMULATOR_SCENARIOS = "skyblip-simulator-scenarios.json".freeze
  FILE = /#{FIRMWARE}|#{SKYPOST_FIRMWARE}|#{INSTALLER}|\A#{Regexp.union(*SIMULATOR_RUNTIME, SIMULATOR_SCENARIOS)}\z/
  LOCAL_TAG = "local".freeze
  SHA256 = /\A[0-9a-f]{64}\z/
  DOWNLOAD_HOSTS = %w[github.com release-assets.githubusercontent.com objects.githubusercontent.com].freeze
  MAX_BYTES = 32 * 1024 * 1024
  BUILD = /\d+\.\d+\.\d+\+\d+/
  USB_LINK_RELEASE = [ 0, 8, 6 ].freeze
  BETA_TAG = /\Av\d+\.\d+\.\d+-beta\.\d+\z/
  KEYS = { "development" => "212602F2", "production" => "88A4BEF5" }.freeze
  RELEASES_CACHE_KEY = "github/releases".freeze
  RELEASES_CACHE_TTL = 1.hour
  ASSET_CACHE_TTL = 7.days
  RACE_CONDITION_TTL = 10.seconds

  def self.all = shelf(published)

  def self.published
    body = Rails.cache.fetch(RELEASES_CACHE_KEY, expires_in: RELEASES_CACHE_TTL, race_condition_ttl: RACE_CONDITION_TTL) do
      fetch_releases_body
    end
    parse_releases(body)
  end

  def self.refresh
    body = fetch_releases_body
    Rails.cache.write(RELEASES_CACHE_KEY, body, expires_in: RELEASES_CACHE_TTL)
    parse_releases(body)
  rescue Unavailable => error
    Rails.logger.warn(error.message)
    nil
  end

  def self.product_of(file)
    file[FIRMWARE, 1] || (SKYPOST_FIRMWARE.match?(file) && !SKYPOST_FACTORY.match?(file) ? "skypost" : nil)
  end

  def self.artifact_of(file)
    if (product = file[INSTALLER, 1])
      [ product, "uf2" ]
    elsif (product = file[FIRMWARE, 1])
      [ product, "signed" ]
    elsif SKYPOST_FACTORY.match?(file)
      [ "skypost", "factory" ]
    elsif SKYPOST_FIRMWARE.match?(file) && file.end_with?(".signed.bin")
      [ "skypost", "signed" ]
    end
  end

  def self.kind_of(file) = FULL_FIRMWARE.match?(file) ? "full" : "base"

  def self.firmware_shelf(releases)
    images = releases.sort_by(&:committed_at).reverse.flat_map { |release| release.firmware_files.map { |file| [ release, file ] } }
    base, full = images.partition { |_release, file| kind_of(file) == "base" }
    base + full
  end

  def self.skypost_factory_shelf(releases = all)
    releases.sort_by(&:committed_at).reverse.flat_map do |release|
      release.skypost_factory_files.map { |file| [ release, file ] }
    end
  end

  def self.skypost_factory(releases = all)
    available = skypost_factory_shelf(releases)
    available.find { |release, _file| release.stable? } ||
      available.find { |release, _file| release.main_development? }
  end

  def self.skypost_shelf(releases = all)
    releases.sort_by(&:committed_at).reverse.flat_map do |release|
      release.skypost_firmware_files.map { |file| [ release, file ] }
    end
  end

  def self.changelog(releases, locale)
    releases.sort_by(&:committed_at).reverse.filter_map do |release|
      changes = release.changes(locale)
      [ release, changes ] if release.version && changes.any?
    end
  end

  def self.shelf(releases)
    newest_first = releases.sort_by(&:committed_at).reverse
    stable = newest_first.find(&:stable?)
    offered = newest_first.select { it.beta? && (stable.nil? || it.committed_at > stable.committed_at) }
    [ *offered, stable, *newest_first.select(&:development?) ].compact
  end

  def self.beta_builds(releases) = releases.select(&:beta?).filter_map(&:build)

  def self.prompt_glass_embed
    if local_simulator
      [ LOCAL_TAG, SIMULATOR_EMBED ]
    elsif Rails.configuration.x.local_simulator_only
      raise Unavailable, "No local simulator build"
    elsif (release = simulator)
      [ release.tag, SIMULATOR_EMBED ]
    else
      raise Unavailable, "No release holds the simulator"
    end
  end

  def self.installers(releases = published, channel: nil)
    newest_first = releases.sort_by(&:committed_at).reverse
    %w[go bravo].index_with do |product|
      holding = newest_first.select { |release| release.installer_file(product) }
      usual = holding.find(&:stable?) || holding.find(&:main_development?)
      chosen = case channel
      when "development" then [ holding.find(&:main_development?), *holding.select(&:development?) ]
      when "beta" then holding.select { it.beta? && (usual.nil? || it.committed_at > usual.committed_at) }.first(1)
      else []
      end
      [ *chosen, usual ].compact.uniq.map { |release| [ release, release.installer_file(product) ] }
    end.compact_blank
  end

  def self.simulator(releases = all)
    available = releases.select(&:simulator?).sort_by(&:committed_at).reverse
    available.find(&:stable?) || available.find(&:main_development?)
  end

  def self.local_simulator
    directory = Rails.configuration.x.simulator_build
    directory if directory && SIMULATOR_RUNTIME.all? { File.file?(File.join(directory, it)) }
  end

  def self.download(tag, file)
    return local_file(file) if tag == LOCAL_TAG
    raise NotFound unless TAG.match?(tag) && FILE.match?(file) && published.any? { it.tag == tag && it.assets.include?(file) }

    Rails.cache.fetch("github/releases/#{tag}/#{file}", expires_in: ASSET_CACHE_TTL, race_condition_ttl: RACE_CONDITION_TTL) do
      uri = URI("https://github.com/#{REPOSITORY}/releases/download/#{tag}/#{file}")
      request(uri, downloads: true).body
    end
  end

  def self.fetch_releases_body
    body = request(URI(API_URL)).body
    parse_releases(body)
    body
  end
  private_class_method :fetch_releases_body

  def self.parse_releases(body)
    entries = JSON.parse(body)
    raise TypeError unless entries.is_a?(Array)

    entries.reject { |entry| entry.fetch("draft") }
      .select { |entry| TAG.match?(entry.fetch("tag_name")) }
      .map { |entry| new(entry) }
  rescue JSON::ParserError, KeyError, TypeError, ArgumentError => error
    raise Unavailable, "Invalid GitHub release list: #{error.class}"
  end
  private_class_method :parse_releases

  def self.request(uri, downloads: false, redirects: 3)
    allowed = downloads ? DOWNLOAD_HOSTS.include?(uri.host) : uri.host == "api.github.com"
    raise Unavailable, "Unexpected GitHub destination" unless uri.scheme == "https" && allowed && uri.userinfo.nil?

    response = Net::HTTP.start(uri.host, uri.port, use_ssl: true, open_timeout: 5, read_timeout: 20, write_timeout: 5) do |http|
      request = Net::HTTP::Get.new(uri)
      request["User-Agent"] = "skyblip-server"
      request["Accept"] = downloads ? "application/octet-stream" : "application/vnd.github+json"
      http.request(request) do |reply|
        body = +"".b
        reply.read_body do |chunk|
          body << chunk
          raise Unavailable, "GitHub response exceeds size limit" if body.bytesize > MAX_BYTES
        end
        reply.body = body
      end
    end

    case response
    when Net::HTTPSuccess
      response
    when Net::HTTPRedirection
      raise Unavailable, "Too many GitHub redirects" unless redirects.positive?

      location = response["location"]
      raise Unavailable, "GitHub redirect without a location" unless location

      request(URI.join(uri, location), downloads:, redirects: redirects - 1)
    when Net::HTTPNotFound
      if downloads
        raise NotFound
      else
        raise Unavailable, "GitHub returned HTTP #{response.code}"
      end
    else
      raise Unavailable, "GitHub returned HTTP #{response.code}"
    end
  rescue Timeout::Error, SocketError, IOError, SystemCallError, OpenSSL::SSL::SSLError, URI::InvalidURIError,
         Net::HTTPBadResponse, Net::ProtocolError => error
    raise Unavailable, "GitHub request failed: #{error.class}"
  end
  private_class_method :request

  def self.local_file(file)
    directory = local_simulator
    raise NotFound unless directory && SIMULATOR_RUNTIME.include?(file)

    File.binread(File.join(directory, file))
  end
  private_class_method :local_file

  attr_reader :tag, :name, :assets, :committed_at, :notes

  def initialize(entry)
    @tag = entry.fetch("tag_name")
    @name = entry.fetch("name").presence || tag
    @asset_metadata = entry.fetch("assets").each_with_object({}) do |asset, metadata|
      digest = asset["digest"].to_s
      sha256 = digest.delete_prefix("sha256:") if digest.start_with?("sha256:")
      metadata[asset.fetch("name")] = { size: asset["size"], sha256: }
    end
    @assets = @asset_metadata.keys
    @prerelease = entry.fetch("prerelease")
    @committed_at = Time.iso8601(entry.fetch("created_at"))
    @notes = Notes.new(entry.fetch("body").to_s)
  end

  def changes(locale)
    if stable? || beta?
      notes.news(locale)
    elsif main_development?
      notes.technical
    else
      []
    end
  end

  def version = development? ? build : tag.delete_prefix("v")
  def build = name[BUILD]

  def usb_link?(product = nil)
    return notes.usb_link?(product) if development?

    match = /\A(\d+)\.(\d+)\.(\d+)/.match(version.to_s)
    return false unless match

    ([ match[1].to_i, match[2].to_i, match[3].to_i ] <=> USB_LINK_RELEASE) >= 0
  end

  def development? = tag.start_with?("dev-")
  def main_development? = /\Adev-\d+\z/.match?(tag)
  def branch? = development? && !main_development?
  def beta? = BETA_TAG.match?(tag)
  def stable? = tag.start_with?("v") && !@prerelease && !beta?
  def track = development? ? "development" : beta? ? "beta" : "release"
  def key = KEYS.fetch(development? ? "development" : "production")
  def url = "https://github.com/#{REPOSITORY}/releases/tag/#{tag}"
  def simulator? = (SIMULATOR_RUNTIME - assets).empty?
  def firmware_files = assets.grep(FIRMWARE)
  def skypost_firmware_files = assets.grep(SKYPOST_FIRMWARE) - skypost_factory_files
  def skypost_factory_files = assets.grep(SKYPOST_FACTORY)
  def asset_size(file) = @asset_metadata.dig(file, :size)
  def asset_sha256(file) = @asset_metadata.dig(file, :sha256)
  def verifiable?(file) = asset_size(file).to_i.positive? && SHA256.match?(asset_sha256(file).to_s)
  def artifact_files(product, kind) = assets.select { self.class.artifact_of(it) == [ product, kind ] }
  def installer_file(product) = assets.find { |asset| asset[INSTALLER, 1] == product }
end
