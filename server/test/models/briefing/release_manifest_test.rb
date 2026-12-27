require "test_helper"
require_relative "../../test_helpers/release_entries"

class Briefing::ReleaseManifestTest < ActiveSupport::TestCase
  include ReleaseEntries

  STATION_USB = "## skyPost\n\n- `.signed.bin` installs over Bluetooth or USB.\n"

  test "a newer release without skyPost assets leaves the last skyPost build of its track visible" do
    catalog = catalog_of(
      release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: go_files("0.9.1")),
      release_entry("dev-4101", build: "0.9.1+4101", at: "2026-12-29T00:00:00Z", assets: go_files("dev-4101")),
      release_entry("v0.9.0", build: "0.9.0+4000", at: "2026-12-25T00:00:00Z", assets: go_files("0.9.0") + skypost_files("0.9.0")),
      release_entry("dev-3999", build: "0.8.9+3999", at: "2026-12-24T00:00:00Z", assets: skypost_files("dev-3999"))
    )

    assert_equal({ "go" => %w[v0.9.1], "skypost" => %w[v0.9.0] }, tags_in(catalog.installers))
    assert_equal %w[0.9.0+4000 0.8.9+3999], catalog.latest_for("skypost", url_for_asset: method(:url_of))[:latest].values_at(:production, :development).map { it[:version] }
    assert_equal %w[0.9.1+4100 0.9.1+4101], catalog.latest_for("go", url_for_asset: method(:url_of))[:latest].values_at(:production, :development).map { it[:version] }
    assert_equal [ nil, nil ], catalog.latest_for("bravo", url_for_asset: method(:url_of))[:latest].values_at(:production, :development)
  end

  test "each artifact kind is chosen on its own" do
    catalog = catalog_of(
      release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: [ "skypost-0.9.1.signed.bin" ]),
      release_entry("v0.9.0", build: "0.9.0+4000", assets: skypost_files("0.9.0"))
    )

    assert_equal "0.9.1+4100", catalog.latest_for("skypost", url_for_asset: method(:url_of)).dig(:latest, :production, :version)
    assert_equal %w[v0.9.0], tags_in(catalog.installers)["skypost"]
  end

  test "a missing production image stays missing, with the development one beside it" do
    latest = catalog_of(release_entry("dev-3952", build: "0.8.5+3952", assets: skypost_files("dev-3952")))
      .latest_for("skypost", url_for_asset: method(:url_of))[:latest]

    assert_nil latest[:production]
    assert_equal "0.8.5+3952", latest.dig(:development, :version)
  end

  test "a track's latest OTA entry holds what the device reads, excludes factory and full images, and falls back when unreadable" do
    readable = release_entry("v0.9.0", build: "0.9.0+4000", assets: [ "skypost-0.9.0.signed.bin", "skypost-0.9.0.factory.bin" ])
    assert_equal({
      product: "skypost",
      latest: {
        production: { version: "0.9.0+4000", size: 500_000, sha256: Digest::SHA256.hexdigest("skypost-0.9.0.signed.bin"), url: "https://skyblip.eu/releases/v0.9.0/skypost-0.9.0.signed.bin" },
        development: nil
      }
    }, catalog_of(readable).latest_for("skypost", url_for_asset: method(:url_of)))

    assert_equal "0.9.0", catalog_of(release_entry("v0.9.0", assets: [ "skypost-0.9.0.signed.bin" ]))
      .latest_for("skypost", url_for_asset: method(:url_of)).dig(:latest, :production, :version)

    go_latest = catalog_of(release_entry("v0.9.0", build: "0.9.0+4000", assets: [ "skyblip-go-0.9.0.full.signed.bin", *go_files("0.9.0") ]))
      .latest_for("go", url_for_asset: method(:url_of)).dig(:latest, :production)
    assert_equal "https://skyblip.eu/releases/v0.9.0/skyblip-go-0.9.0.signed.bin", go_latest[:url]

    name = "skypost-0.9.1.signed.bin"
    [ release_asset(name, size: nil), release_asset(name, size: 0), release_asset(name).except("digest"), release_asset(name, sha256: "A" * 64),
      release_asset("skypost-#{"x" * 160}.signed.bin") ].each do |asset|
      newer = release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: [ asset ])
      assert_equal "0.9.0+4000", catalog_of(newer, readable).latest_for("skypost", url_for_asset: method(:url_of)).dig(:latest, :production, :version), asset.inspect
      assert_nil catalog_of(newer).latest_for("skypost", url_for_asset: method(:url_of)).dig(:latest, :production)
    end
  end

  test "the longest OTA entries a station can read stay under 1,000 bytes" do
    longest = ->(tag, build, at) do
      name = "skypost-.signed.bin"
      room = Briefing::ReleaseManifest::LONGEST_OTA_URL - url_of(Release.new(release_entry(tag)), name).bytesize
      release_entry(tag, build:, at:, assets: [ release_asset(name.sub("-.", "-#{"x" * room}."), size: 2**32 - 1) ])
    end
    latest = catalog_of(
      longest.call("v255.255.6553", "255.255.6553+42949672", "2026-12-25T00:00:00Z"),
      longest.call("dev-4294967295", "255.255.6553+42949673", "2026-12-26T00:00:00Z")
    ).latest_for("skypost", url_for_asset: method(:url_of))

    latest[:latest].each_value { assert_equal [ Briefing::ReleaseManifest::LONGEST_OTA_URL, Briefing::ReleaseManifest::LONGEST_OTA_VERSION ], [ it[:url].bytesize, it[:version].length ] }
    assert_operator latest.to_json.bytesize, :<, 1000
  end

  test "runtime USB is each product's own" do
    images = catalog_of(release_entry("dev-3952", build: "0.8.5+3952", body: STATION_USB, assets: go_files("dev-3952") + skypost_files("dev-3952"))).images

    assert images.find { it[:product] == "skypost" }[:usb_link]
    assert_not images.find { it[:product] == "go" }[:usb_link]
  end

  test "a USB install takes the newest stable release holding the product's installer, else the newest main build, never a branch's" do
    main = release_entry("dev-1005", build: "0.1.0+1005", at: "2026-10-14T00:00:00Z", assets: [ "skyblip-go-dev-1005.uf2", "skyblip-bravo-dev-1005.uf2", "skypost-dev-1005.factory.bin" ])
    branch = release_entry("dev-1010-feat-x", build: "0.1.0+1010", at: "2026-10-15T00:00:00Z", assets: [ "skyblip-go-dev-1010-feat-x.uf2" ])
    stable = release_entry("v0.1.0", build: "0.1.0+1000", at: "2026-10-01T00:00:00Z", assets: go_files("0.1.0"))

    installers = catalog_of(main, branch, stable).installers

    assert_equal({ "go" => %w[v0.1.0], "bravo" => %w[dev-1005], "skypost" => %w[dev-1005] }, tags_in(installers))
    assert_empty catalog_of(branch).installers
  end

  test "a USB install from the development channel chooses the newest main build first, then lists every development build and the release" do
    older_stable = release_entry("v0.0.9", at: "2026-09-01T00:00:00Z", assets: go_files("0.0.9"))
    stable = release_entry("v0.1.0", at: "2026-10-01T00:00:00Z", assets: go_files("0.1.0"))
    main = release_entry("dev-1005", build: "0.1.0+1005", at: "2026-10-14T00:00:00Z", assets: go_files("dev-1005"))
    branch = release_entry("dev-1010-feat-x", build: "0.1.0+1010", at: "2026-10-15T00:00:00Z", assets: go_files("dev-1010-feat-x"))

    assert_equal %w[dev-1005 dev-1010-feat-x v0.1.0], tags_in(catalog_of(older_stable, stable, main, branch).installers(channel: "development"))["go"]
    assert_equal %w[dev-1010-feat-x], tags_in(catalog_of(branch).installers(channel: "development"))["go"]
  end

  test "a USB install from the beta channel chooses the newest beta past the release, then the release" do
    stable = release_entry("v0.1.0", at: "2026-10-01T00:00:00Z", assets: go_files("0.1.0"))
    passed = release_entry("v0.1.0-beta.1", at: "2026-09-20T00:00:00Z", assets: go_files("0.1.0-beta.1"))
    beta = release_entry("v0.2.0-beta.1", at: "2026-10-12T00:00:00Z", assets: go_files("0.2.0-beta.1"))

    assert_equal %w[v0.2.0-beta.1 v0.1.0], tags_in(catalog_of(passed, stable, beta).installers(channel: "beta"))["go"]
    assert_equal %w[v0.1.0], tags_in(catalog_of(passed, stable, beta).installers)["go"]
  end

  test "the firmware shelf lists every product's base image newest first, then every full one" do
    older = release_entry("dev-1002", build: "0.1.0+1002", at: "2026-10-14T00:00:00Z", assets: [ "skyblip-go-dev-1002.full.signed.bin", "skyblip-go-dev-1002.signed.bin" ])
    newer = release_entry("dev-1005", build: "0.1.0+1005", at: "2026-10-15T00:00:00Z", assets: [ "skyblip-go-dev-1005.full.signed.bin", "skyblip-go-dev-1005.signed.bin", "skypost-dev-1005.signed.bin" ])

    assert_equal [ %w[go skyblip-go-dev-1005.signed.bin], %w[skypost skypost-dev-1005.signed.bin], %w[go skyblip-go-dev-1002.signed.bin],
                   %w[go skyblip-go-dev-1005.full.signed.bin], %w[go skyblip-go-dev-1002.full.signed.bin] ],
      catalog_of(older, newer).images.map { it.values_at(:product, :file) }
  end

  private
    def catalog_of(*entries) = Briefing::ReleaseManifest.new(entries.map { Release.new(it) })

    def tags_in(installers) = installers.transform_values { |builds| builds.map { it[:tag] } }

    def url_of(release, file) = "https://skyblip.eu/releases/#{release.tag}/#{file}"

    def go_files(version) = [ "skyblip-go-#{version}.signed.bin", "skyblip-go-#{version}.uf2" ]

    def skypost_files(version) = [ "skypost-#{version}.factory.bin", "skypost-#{version}.signed.bin" ]
end
