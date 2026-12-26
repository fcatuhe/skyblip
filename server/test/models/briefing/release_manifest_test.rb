require "test_helper"
require_relative "../../test_helpers/release_entries"

class Briefing::ReleaseManifestTest < ActiveSupport::TestCase
  include ReleaseEntries

  NEWS = "## What's new\n\n- A dimmer light.\n\n## Nouveautés\n\n- Une lumière plus douce.\n"
  STATION_USB = "## skyPost\n\n- `.signed.bin` installs over Bluetooth or USB.\n"

  test "a newer release without skyPost assets leaves the last skyPost build of its track visible" do
    products = manifest(
      release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: go_files("0.9.1")),
      release_entry("dev-4101", build: "0.9.1+4101", at: "2026-12-29T00:00:00Z", assets: go_files("dev-4101")),
      release_entry("v0.9.0", build: "0.9.0+4000", at: "2026-12-25T00:00:00Z", assets: go_files("0.9.0") + skypost_files("0.9.0")),
      release_entry("dev-3999", build: "0.8.9+3999", at: "2026-12-24T00:00:00Z", assets: skypost_files("dev-3999"))
    )["products"]

    assert_equal [ "v0.9.1", nil, "dev-4101" ], latest_tags(products, "go", "uf2")
    %w[factory signed].each { assert_equal [ "v0.9.0", nil, "dev-3999" ], latest_tags(products, "skypost", it) }
    assert_equal [ nil, nil, nil ], latest_tags(products, "bravo", "signed")
    assert_empty products.dig("bravo", "artifacts", "signed", "builds")
  end

  test "each artifact kind is chosen on its own" do
    products = manifest(
      release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: [ "skypost-0.9.1.signed.bin" ]),
      release_entry("v0.9.0", build: "0.9.0+4000", assets: skypost_files("0.9.0"))
    )["products"]

    assert_equal "v0.9.1", latest_tags(products, "skypost", "signed").first
    assert_equal "v0.9.0", latest_tags(products, "skypost", "factory").first
  end

  test "a missing production image stays missing, with the development one beside it" do
    products = manifest(release_entry("dev-3952", build: "0.8.5+3952", assets: skypost_files("dev-3952")))["products"]

    assert_equal [ nil, nil, "dev-3952" ], latest_tags(products, "skypost", "factory")
    assert_equal [ nil, nil, "dev-3952" ], latest_tags(products, "skypost", "signed")
  end

  test "a beta is latest only past the release, and a branch build is listed as one and never latest" do
    entries = [
      release_entry("dev-4200-feat-x", build: "0.9.2+4200", at: "2026-12-30T00:00:00Z", assets: go_files("dev-4200-feat-x")),
      release_entry("v0.9.1-beta.1", build: "0.9.1+4050", at: "2026-12-27T00:00:00Z", assets: go_files("0.9.1-beta.1")),
      release_entry("v0.9.0", build: "0.9.0+4000", assets: go_files("0.9.0"))
    ]
    catalog = manifest(*entries)

    assert_equal [ "v0.9.0", "v0.9.1-beta.1", nil ], latest_tags(catalog["products"], "go", "uf2")
    assert_equal [ [ "dev-4200-feat-x", true ], [ "v0.9.1-beta.1", false ], [ "v0.9.0", false ] ],
      catalog.dig("products", "go", "artifacts", "uf2", "builds").map { it.values_at("tag", "branch") }
    assert_equal [ "0.9.1+4050" ], catalog["beta_builds"]

    superseded = manifest(release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-31T00:00:00Z", assets: go_files("0.9.1")), *entries)
    assert_equal [ "v0.9.1", nil, nil ], latest_tags(superseded["products"], "go", "uf2")
  end

  test "an entry says what to check before a write" do
    station = manifest(release_entry("dev-3952", build: "0.8.5+3952", body: STATION_USB, assets: skypost_files("dev-3952")))
      .dig("products", "skypost", "artifacts", "factory", "latest", "development")

    assert_equal({
      "tag" => "dev-3952", "name" => "skyBlip dev 0.8.5+3952", "track" => "development", "branch" => false,
      "version" => "0.8.5+3952", "build" => "0.8.5+3952", "committed_at" => "2026-12-25T00:00:00Z",
      "board" => "t_beam_supreme", "kind" => "factory", "full" => false, "class" => "0545ac4c7bfa5292a1b3e0690ec49dda", "key" => "212602F2",
      "file" => "skypost-dev-3952.factory.bin", "size" => 500_000, "sha256" => Digest::SHA256.hexdigest("skypost-dev-3952.factory.bin"),
      "url" => "/releases/dev-3952/skypost-dev-3952.factory.bin",
      "release_url" => "https://github.com/fcatuhe/skyblip/releases/tag/dev-3952", "usb_link" => true
    }, station)
  end

  test "runtime USB is each product's own" do
    products = manifest(release_entry("dev-3952", build: "0.8.5+3952", body: STATION_USB, assets: go_files("dev-3952") + skypost_files("dev-3952")))["products"]

    assert products.dig("skypost", "artifacts", "signed", "latest", "development", "usb_link")
    assert_not products.dig("go", "artifacts", "signed", "latest", "development", "usb_link")
  end

  test "the full Go image is listed beside the usual one and is never the latest" do
    signed = manifest(release_entry("v0.9.0", build: "0.9.0+4000", assets: [ "skyblip-go-0.9.0.full.signed.bin", *go_files("0.9.0") ]))
      .dig("products", "go", "artifacts", "signed")

    assert_equal "skyblip-go-0.9.0.signed.bin", signed.dig("latest", "release", "file")
    assert_equal [ [ "skyblip-go-0.9.0.full.signed.bin", true ], [ "skyblip-go-0.9.0.signed.bin", false ] ], signed["builds"].map { it.values_at("file", "full") }
  end

  test "an image without its size or digest is not offered, and the one before it is" do
    unsized = release_asset("skypost-0.9.1.signed.bin", size: 0)
    undigested = release_asset("skypost-0.9.1.factory.bin").except("digest")
    products = manifest(
      release_entry("v0.9.1", build: "0.9.1+4100", at: "2026-12-28T00:00:00Z", assets: [ unsized, undigested ]),
      release_entry("v0.9.0", build: "0.9.0+4000", assets: skypost_files("0.9.0"))
    )["products"]

    %w[signed factory].each { assert_equal "v0.9.0", latest_tags(products, "skypost", it).first }
  end

  test "the changelog is told in the reader's language" do
    entry = release_entry("v0.9.0", build: "0.9.0+4000", body: NEWS, assets: go_files("0.9.0"))

    assert_equal [ "A dimmer light." ], manifest(entry, locale: :en)["changelog"].sole["changes"].map { it["text"] }
    assert_equal [ "Une lumière plus douce." ], manifest(entry, locale: :fr)["changelog"].sole["changes"].map { it["text"] }
  end

  test "each language is cached for itself, for five minutes" do
    with_memory_cache do
      Rails.cache.write(Release::RELEASES_CACHE_KEY, [ release_entry("v0.9.0", body: NEWS) ].to_json)
      assert_equal [ "A dimmer light.", "Une lumière plus douce." ], %i[en fr].map { said(it) }

      Rails.cache.write(Release::RELEASES_CACHE_KEY, [ release_entry("v0.9.0", body: "## What's new\n\n- Rewritten.\n") ].to_json)
      assert_equal "A dimmer light.", said(:en)
      travel(5.minutes + 1.second) { assert_equal "Rewritten.", said(:en) }
    end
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

    def manifest(*entries, locale: :en) = JSON.parse(Briefing::ReleaseManifest.new(entries.map { Release.new(it) }, locale:).to_json)

    def said(locale) = Briefing::ReleaseManifest.current(locale:)["changelog"].sole["changes"].sole["text"]

    def latest_tags(products, product, kind) = products.dig(product, "artifacts", kind, "latest").values_at("release", "beta", "development").map { it&.fetch("tag") }

    def go_files(version) = [ "skyblip-go-#{version}.signed.bin", "skyblip-go-#{version}.uf2" ]

    def skypost_files(version) = [ "skypost-#{version}.factory.bin", "skypost-#{version}.signed.bin" ]
end
