require "digest"
require_relative "recorded_geolite_archive"

module CachedYamlCassetteSerializer
  @cache = {}

  def self.file_extension = "yml"

  def self.serialize(hash) = VCR::Cassette::Serializers::YAML.serialize(hash)

  def self.deserialize(string)
    return VCR::Cassette::Serializers::YAML.deserialize(string) if ENV["CASSETTES_RECORD"] == "1"

    key = Digest::SHA256.hexdigest(string)
    dumped = @cache[key] ||= Marshal.dump(VCR::Cassette::Serializers::YAML.deserialize(string))
    Marshal.load(dumped)
  end
end

VCR.configure do |config|
  config.cassette_serializers[:cached_yaml] = CachedYamlCassetteSerializer
  config.ignore_localhost = true
  config.allow_http_connections_when_no_cassette = false
  config.cassette_library_dir = "test/vcr_cassettes"
  config.hook_into :webmock
  config.default_cassette_options = {
    record: ENV["CASSETTES_RECORD"] == "1" ? :all : :once,
    serialize_with: :cached_yaml
  }

  signed_assets = "https://release-assets.githubusercontent.com/"
  signed = ->(url) { url&.start_with?(signed_assets) && !url.start_with?("#{signed_assets}recorded-asset/") }
  recorded_asset = ->(signed_url) do
    file = URI.decode_www_form(URI(signed_url).query.to_s).to_h.fetch("rscd")[/filename=([^;]+)/, 1]
    "#{signed_assets}recorded-asset/#{file}"
  end
  config.before_record do |interaction|
    location = interaction.response.headers["Location"]&.first
    if signed.(location)
      interaction.response.headers["Location"] = [ recorded_asset.(location) ]
    elsif signed.(interaction.request.uri)
      interaction.request.uri = recorded_asset.(interaction.request.uri)
    end
  end

  presigned = ->(url) { url&.include?("X-Amz-Signature=") }
  config.before_record do |interaction|
    location = interaction.response.headers["Location"]&.first
    interaction.response.headers["Location"] = [ location.split("?").first ] if presigned.(location)
    interaction.request.uri = interaction.request.uri.split("?").first if presigned.(interaction.request.uri)

    stand_in = case interaction.request.uri
    when %r{/GeoLite2-City_\d+\.tar\.gz\z} then RecordedGeoliteArchive.tar_gz
    when %r{/GeoLite2-City_\d+\.tar\.gz\.sha256\z} then RecordedGeoliteArchive.sha256
    end
    if stand_in
      interaction.response.body = stand_in
      interaction.response.headers["Content-Length"] = [ stand_in.bytesize.to_s ]
    end
  end

  config.filter_sensitive_data("<MAXMIND_LICENSE_KEY>") do |interaction|
    interaction.request.headers["Authorization"]&.first if interaction.request.uri.include?("maxmind.com")
  end
end
