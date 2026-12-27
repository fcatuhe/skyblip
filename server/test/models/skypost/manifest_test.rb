require "test_helper"
require_relative "../../test_helpers/release_entries"

class Skypost::ManifestTest < ActiveSupport::TestCase
  include ReleaseEntries

  test "factory binaries stay out of OTA and only match their own build" do
    factory = "skypost-1.0.0.factory.bin"
    signed = "skypost-1.0.0.signed.bin"
    other = "skypost-1.0.1.signed.bin"
    release = Release.new(
      "tag_name" => "v1.0.0", "name" => "", "prerelease" => false, "body" => "",
      "created_at" => "2026-12-25T00:00:00Z",
      "assets" => [ factory, signed, other, "go.factory.bin" ].map { |file| { "name" => file } }
    )

    assert_equal [ signed, other ], release.skypost_firmware_files
    assert_match Release::FILE, factory
  end

  test "a track's latest entry holds what the station reads and nothing else" do
    assert_equal({
      product: "skypost",
      latest: {
        production: { version: "0.9.0+4000", size: 500_000, sha256: Digest::SHA256.hexdigest("skypost-0.9.0.signed.bin"), url: "https://skyblip.eu/releases/v0.9.0/skypost-0.9.0.signed.bin" },
        development: nil
      }
    }, manifest(release_entry("v0.9.0", build: "0.9.0+4000", assets: [ "skypost-0.9.0.signed.bin", "skypost-0.9.0.factory.bin" ])))
  end

  test "a stable release titled without its build is offered by its version" do
    assert_equal "0.9.0", manifest(release_entry("v0.9.0", assets: [ "skypost-0.9.0.signed.bin" ])).dig(:latest, :production, :version)
  end

  test "an entry the station could not read or check gives way to the one before it" do
    readable = release_entry("v0.9.0", build: "0.9.0+4000", assets: [ "skypost-0.9.0.signed.bin" ])
    name = "skypost-0.9.1.signed.bin"
    [ release_asset(name, size: nil), release_asset(name, size: 0), release_asset(name).except("digest"), release_asset(name, sha256: "A" * 64),
      release_asset("skypost-#{"x" * 160}.signed.bin") ].each do |asset|
      newer = release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: [ asset ])
      assert_equal "0.9.0+4000", manifest(newer, readable).dig(:latest, :production, :version), asset.inspect
      assert_nil manifest(newer).dig(:latest, :production)
    end
  end

  test "the longest entries a station can read stay under 1,000 bytes" do
    longest = ->(tag, build, at) do
      name = "skypost-.signed.bin"
      room = Skypost::Manifest::LONGEST_URL - url_of(Release.new(release_entry(tag)), name).bytesize
      release_entry(tag, build:, at:, assets: [ release_asset(name.sub("-.", "-#{"x" * room}."), size: 2**32 - 1) ])
    end
    latest = manifest(longest.call("v255.255.6553", "255.255.6553+42949672", "2026-12-25T00:00:00Z"), longest.call("dev-4294967295", "255.255.6553+42949673", "2026-12-26T00:00:00Z"))

    latest[:latest].each_value { assert_equal [ Skypost::Manifest::LONGEST_URL, Skypost::Manifest::LONGEST_VERSION ], [ it[:url].bytesize, it[:version].length ] }
    assert_operator latest.to_json.bytesize, :<, 1000
  end

  private
    def manifest(*entries) = Skypost::Manifest.new(Release.skypost_shelf(entries.map { Release.new(it) }), url_for_asset: method(:url_of)).as_json

    def url_of(release, file) = "https://skyblip.eu/releases/#{release.tag}/#{file}"
end
