require "test_helper"
require "fugit"
require_relative "../../../lib/firmware_tree"

class ReleaseTest < ActiveSupport::TestCase
  test "a simulator release must have all three runtime files, the scenarios aside" do
    assert_not release("dev-1005", assets: %w[skyblip-simulator-embed.js]).simulator?

    complete = release("dev-1005", assets: Release::SIMULATOR_RUNTIME)
    assert complete.simulator?
    assert complete.development?
  end

  test "a release from before the rename holds no simulator" do
    old = release("v0.8.0", assets: %w[skyblip_simulator.js skyblip_simulator.wasm embed.js scenarios.json])

    assert_not old.simulator?
    assert_no_match Release::FILE, "skyblip_simulator.wasm"
    assert_match Release::FILE, "skyblip-simulator-scenarios.json"
  end

  test "firmware offerings exclude arbitrary release attachments" do
    stable = release("v0.1.0", name: nil, assets: %w[skyblip-go-0.1.0.signed.bin skyblip-go-0.1.0.full.signed.bin SHA256SUMS evil.js])

    assert_equal "v0.1.0", stable.name
    assert_equal "release", stable.track
    assert_equal %w[skyblip-go-0.1.0.signed.bin skyblip-go-0.1.0.full.signed.bin], stable.firmware_files
  end

  test "each key is named after its file in firmware/keys, with its KEYHASH prefix" do
    keys = %w[development production].index_with do |name|
      der = OpenSSL::PKey.read(Rails.root.join("../firmware/keys/#{name}.pub.pem").read).public_to_der
      OpenSSL::Digest::SHA256.hexdigest(der).first(8).upcase
    end

    assert_equal keys, Release::KEYS
    assert_equal "212602F2", release("dev-1005").key
    assert_equal "88A4BEF5", release("v0.1.0").key
  end

  test "every product the firmware declares is offered under its own name" do
    FirmwareTree.new(Rails.root.join("../firmware").to_s).products.each do |product|
      assert_equal product.delete_prefix("skyblip_"), Release.product_of("#{product.tr("_", "-")}-0.1.0.signed.bin"), product
    end
  end

  test "a release offers every product's images, each under the product its file names" do
    release = release("dev-1010", assets: %w[skyblip-go-dev-1010.signed.bin skyblip-go-dev-1010.full.signed.bin skyblip-bravo-dev-1010.signed.bin
                                             skyblip-tango-dev-1010.signed.bin embed.js])

    assert_equal %w[skyblip-go-dev-1010.signed.bin skyblip-go-dev-1010.full.signed.bin skyblip-bravo-dev-1010.signed.bin], release.firmware_files
    assert_equal %w[go go bravo], release.firmware_files.map { |file| Release.product_of(file) }
    assert_nil Release.product_of("embed.js")
  end

  test "a USB install takes the newest stable release holding the product's .uf2, else the newest main build, never a branch's" do
    main = release("dev-1005", prerelease: true, committed_at: "2026-10-14T00:00:00Z", assets: %w[skyblip-go-dev-1005.uf2 skyblip-bravo-dev-1005.uf2])
    branch = release("dev-1010-feat-x", prerelease: true, committed_at: "2026-10-15T00:00:00Z", assets: %w[skyblip-go-dev-1010-feat-x.uf2])
    stable = release("v0.1.0", committed_at: "2026-10-01T00:00:00Z", assets: %w[skyblip-go-0.1.0.uf2 skyblip-go-0.1.0.signed.bin])

    installers = Release.installers([ main, branch, stable ])

    assert_equal [ [ "v0.1.0", "skyblip-go-0.1.0.uf2" ] ], installers.fetch("go").map { |release, file| [ release.tag, file ] }
    assert_equal [ [ "dev-1005", "skyblip-bravo-dev-1005.uf2" ] ], installers.fetch("bravo").map { |release, file| [ release.tag, file ] }
    assert_empty Release.installers([ branch ])
  end

  test "a USB install from the development channel chooses the newest main build first, then lists every development build and the release" do
    older_stable = release("v0.0.9", committed_at: "2026-09-01T00:00:00Z", assets: %w[skyblip-go-0.0.9.uf2])
    stable = release("v0.1.0", committed_at: "2026-10-01T00:00:00Z", assets: %w[skyblip-go-0.1.0.uf2])
    candidate = release("v0.2.0-rc1", prerelease: true, committed_at: "2026-10-12T00:00:00Z", assets: %w[skyblip-go-0.2.0-rc1.uf2])
    main = release("dev-1005", prerelease: true, committed_at: "2026-10-14T00:00:00Z", assets: %w[skyblip-go-dev-1005.uf2 skyblip-bravo-dev-1005.uf2])
    branch = release("dev-1010-feat-x", prerelease: true, committed_at: "2026-10-15T00:00:00Z", assets: %w[skyblip-go-dev-1010-feat-x.uf2])

    installers = Release.installers([ older_stable, stable, candidate, main, branch ], channel: "development")

    assert_equal %w[dev-1005 dev-1010-feat-x v0.1.0], installers.fetch("go").map { |release, _file| release.tag }
    assert_equal %w[dev-1005], installers.fetch("bravo").map { |release, _file| release.tag }
    assert_equal [ "dev-1010-feat-x" ], Release.installers([ branch ], channel: "development").fetch("go").map { |release, _file| release.tag }
  end

  test "a USB install from the beta channel chooses the newest beta past the release, then the release" do
    stable = release("v0.1.0", committed_at: "2026-10-01T00:00:00Z", assets: %w[skyblip-go-0.1.0.uf2])
    passed = release("v0.1.0-beta.1", prerelease: true, committed_at: "2026-09-20T00:00:00Z", assets: %w[skyblip-go-0.1.0-beta.1.uf2])
    beta = release("v0.2.0-beta.1", prerelease: true, committed_at: "2026-10-12T00:00:00Z", assets: %w[skyblip-go-0.2.0-beta.1.uf2])

    assert_equal %w[v0.2.0-beta.1 v0.1.0], Release.installers([ passed, stable, beta ], channel: "beta").fetch("go").map { |release, _file| release.tag }
    assert_equal %w[v0.1.0], Release.installers([ passed, stable, beta ]).fetch("go").map { |release, _file| release.tag }
  end

  test "a build is offered by when its commit was made, not by when its run published it" do
    newer = release("dev-2032", prerelease: true, committed_at: "2026-11-19T07:26:25Z", published_at: "2026-11-19T07:33:56Z", assets: %w[skyblip-go-dev-2032.uf2 skyblip-go-dev-2032.signed.bin] + Release::SIMULATOR_RUNTIME)
    older = release("dev-2030", prerelease: true, committed_at: "2026-11-19T07:23:13Z", published_at: "2026-11-19T07:36:10Z", assets: %w[skyblip-go-dev-2030.uf2 skyblip-go-dev-2030.signed.bin] + Release::SIMULATOR_RUNTIME)

    assert_equal %w[dev-2032 dev-2030], Release.shelf([ older, newer ]).map(&:tag)
    assert_equal "dev-2032", Release.installers([ older, newer ]).fetch("go").first.first.tag
    assert_equal "dev-2032", Release.simulator([ older, newer ]).tag
    assert_equal "skyblip-go-dev-2032.signed.bin", Release.firmware_shelf([ older, newer ]).first.last
  end

  test "a tag naming a product is no release" do
    assert Release::TAG.match?("dev-1010-bravo-fix")
    assert_not Release::TAG.match?("bravo-dev-1010")
    assert_not Release::TAG.match?("bravo-v0.2.0")
    assert_raises(Release::NotFound) { Release.download("bravo-dev-1010", "skyblip-bravo-dev-1010.signed.bin") }
  end

  test "the shelf lists the published development builds newest first, a branch's included" do
    releases = VCR.use_cassette("github/releases") { Release.all }

    assert_equal %w[dev-1765 dev-1758 dev-1748 dev-1673-feat-bravo-adsb-trial], releases.map(&:tag)
  end

  test "the shelf keeps the newest stable release and every development build, never a release candidate" do
    older_stable = release("v0.1.0", committed_at: "2026-10-01T00:00:00Z")
    newer_stable = release("v0.2.0", committed_at: "2026-10-10T00:00:00Z")
    candidate = release("v0.3.0-rc1", prerelease: true, committed_at: "2026-10-12T00:00:00Z")
    main = release("dev-1005", prerelease: true, committed_at: "2026-10-14T00:00:00Z")
    branch = release("dev-1010-feat-x", prerelease: true, committed_at: "2026-10-15T00:00:00Z")

    assert_equal %w[v0.2.0 dev-1010-feat-x dev-1005], Release.shelf([ older_stable, main, candidate, branch, newer_stable ]).map(&:tag)
  end

  test "the shelf offers every beta build newer than the latest release, and Briefing knows the build of every beta" do
    passed = release("v0.2.0-beta.1", name: "skyBlip beta 0.2.0+990", prerelease: true, committed_at: "2026-10-05T00:00:00Z")
    stable = release("v0.2.0", committed_at: "2026-10-10T00:00:00Z")
    first = release("v0.3.0-beta.1", name: "skyBlip beta 0.3.0+1001", prerelease: true, committed_at: "2026-10-12T00:00:00Z")
    second = release("v0.3.0-beta.2", prerelease: true, committed_at: "2026-10-13T00:00:00Z")
    main = release("dev-1005", prerelease: true, committed_at: "2026-10-14T00:00:00Z")

    assert_equal %w[v0.3.0-beta.2 v0.3.0-beta.1 v0.2.0 dev-1005], Release.shelf([ passed, main, first, stable, second ]).map(&:tag)
    assert_equal %w[0.2.0+990 0.3.0+1001], Release.beta_builds([ passed, main, first, stable, second ])
  end

  test "a beta is signed like a release and named by its tag, but is never the stable release" do
    beta = release("v0.3.0-beta.1", committed_at: "2026-10-12T00:00:00Z")

    assert beta.beta?
    assert_not beta.stable?
    assert_equal [ "beta", "88A4BEF5", "0.3.0-beta.1" ], [ beta.track, beta.key, beta.version ]
    assert_not release("v0.3.0").beta?
  end

  test "every release names its build in its title, and one from before has none" do
    assert_equal "0.8.2+3014", release("v0.8.2", name: "skyBlip 0.8.2+3014").build
    assert_equal "0.8.3+3246", release("v0.8.3-beta.1", name: "skyBlip beta 0.8.3+3246").build
    assert_equal "0.8.3+3315", release("dev-3315", name: "skyBlip dev 0.8.3+3315").build
    assert_nil release("v0.8.1", name: "v0.8.1").build
    assert release("dev-1010-feat-x").branch?
    assert_not release("dev-1010").branch?
  end

  test "the firmware shelf lists every base image newest first, then every full one" do
    older = release("dev-1002", committed_at: "2026-10-14T00:00:00Z", assets: %w[skyblip-go-dev-1002.full.signed.bin skyblip-go-dev-1002.signed.bin])
    newer = release("dev-1005", committed_at: "2026-10-15T00:00:00Z", assets: %w[skyblip-go-dev-1005.full.signed.bin skyblip-go-dev-1005.signed.bin])

    assert_equal %w[skyblip-go-dev-1005.signed.bin skyblip-go-dev-1002.signed.bin skyblip-go-dev-1005.full.signed.bin skyblip-go-dev-1002.full.signed.bin],
                 Release.firmware_shelf([ older, newer ]).map(&:last)
  end

  test "the simulator prefers the newest stable release, then the newest main build" do
    older_stable = release("v0.1.0", committed_at: "2026-10-01T00:00:00Z", assets: Release::SIMULATOR_RUNTIME)
    newer_stable = release("v0.2.0", committed_at: "2026-10-10T00:00:00Z", assets: Release::SIMULATOR_RUNTIME)
    candidate = release("v0.3.0-rc1", prerelease: true, committed_at: "2026-10-12T00:00:00Z", assets: Release::SIMULATOR_RUNTIME)
    branch = release("dev-1010-feat-x", prerelease: true, committed_at: "2026-10-15T00:00:00Z", assets: Release::SIMULATOR_RUNTIME)
    main = release("dev-1005", prerelease: true, committed_at: "2026-10-14T00:00:00Z", assets: Release::SIMULATOR_RUNTIME)

    assert_equal "v0.2.0", Release.simulator([ branch, candidate, newer_stable, main, older_stable ]).tag
    assert_equal "dev-1005", Release.simulator([ branch, candidate, main ]).tag
    assert_nil Release.simulator([ branch ])
  end

  test "the prompt glass is drawn with the local build when one is complete" do
    Dir.mktmpdir do |directory|
      Release::SIMULATOR_RUNTIME.each { |file| FileUtils.touch(File.join(directory, file)) }

      with_config(simulator_build: directory) { assert_equal [ Release::LOCAL_TAG, "skyblip-simulator-embed.js" ], Release.prompt_glass_embed }
    end
  end

  test "with only the local build allowed, an incomplete one refuses the prompt glass rather than reach GitHub" do
    Dir.mktmpdir do |directory|
      FileUtils.touch(File.join(directory, "skyblip-simulator-embed.js"))

      with_config(simulator_build: directory, local_simulator_only: true) do
        assert_raises(Release::Unavailable) { Release.prompt_glass_embed }
      end
    end
  end

  test "without a local build, the prompt glass takes the newest stable release that holds the simulator" do
    with_config(simulator_build: nil, local_simulator_only: false) do
      assert_equal [ "v0.8.1", "skyblip-simulator-embed.js" ], VCR.use_cassette("github/simulator") { Release.prompt_glass_embed }
    end
  end

  test "the simulator is in no release when none holds its files" do
    assert_nil Release.simulator([ release("dev-1005", prerelease: true, assets: %w[skyblip-simulator-embed.js]) ])
  end

  test "the changelog holds a stable release's news and a main build's technical changes, newest first" do
    stable = release("v0.2.0", committed_at: "2026-10-10T00:00:00Z", body: "## What's new\n\n- The alarm warbles.\n\n## What's Changed\n* feat: warble by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/130\n")
    main = release("dev-1005", name: "skyBlip dev 0.1.0+1005", prerelease: true, committed_at: "2026-10-14T00:00:00Z",
                               body: "## What's Changed\n* ui: draw traffic by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/127\n")
    branch = release("dev-1010-feat-x", name: "skyBlip dev 0.1.0+1010 (feat-x)", prerelease: true, body: "## What's Changed\n* feat: x\n")
    silent = release("dev-1002", name: "skyBlip dev 0.1.0+1002", prerelease: true, body: nil)

    changelog = Release.changelog([ stable, branch, silent, main ], :en)

    assert_equal [ [ "0.1.0+1005", "development" ], [ "0.2.0", "release" ] ], changelog.map { |release, _| [ release.version, release.track ] }
    assert_equal [ [ "ui: draw traffic" ], [ "The alarm warbles." ] ], changelog.map { |_, changes| changes.map(&:text) }
  end

  test "usb_link? trusts the release notes for development builds and the release triple for tagged releases" do
    bluetooth_only = "## skyBlip Go\n\n- `.signed.bin` installs over Bluetooth only."
    bluetooth_or_usb = "## skyBlip Go\n\n- `.signed.bin` installs over Bluetooth or USB."

    assert_not release("v0.8.5").usb_link?
    assert_not release("dev-3828-feat-dim-status-lamp", name: "skyBlip dev 0.8.5+3828", prerelease: true).usb_link?
    assert_not release("dev-3825", name: "skyBlip dev 0.8.5+3825", prerelease: true, body: bluetooth_only).usb_link?
    assert release("dev-3840-feat-usb-link", name: "skyBlip dev 0.8.5+3840", prerelease: true, body: bluetooth_or_usb).usb_link?
    assert release("dev-3840-feat-usb-link", name: "skyBlip dev 0.8.5+3840", prerelease: true, body: bluetooth_or_usb).usb_link?("go")
    assert_not release("dev-3840-feat-usb-link", name: "skyBlip dev 0.8.5+3840", prerelease: true, body: bluetooth_or_usb).usb_link?("bravo")
    assert release("v0.8.6").usb_link?
    assert release("v0.9.0-beta.1", prerelease: true).usb_link?
  end

  private
    def release(tag, name: "skyBlip", prerelease: false, committed_at: "2026-10-17T00:00:00Z", published_at: committed_at, assets: [], body: nil)
      Release.new("tag_name" => tag, "name" => name, "prerelease" => prerelease, "created_at" => committed_at, "published_at" => published_at,
                  "assets" => assets.map { |asset| { "name" => asset } }, "body" => body)
    end

  test "the release list is asked of GitHub once, then read from the cache" do
    with_memory_cache do
      VCR.use_cassette("github/releases") do
        first = Release.all
        assert_equal first.map(&:tag), Release.all.map(&:tag)
      end
    end
  end

  test "refresh warms the release list cache and keeps the cached list when GitHub is unavailable" do
    with_memory_cache do
      refreshed = VCR.use_cassette("github/releases") { Release.refresh }

      assert_equal refreshed.map(&:tag), Release.published.map(&:tag)
      assert_nil VCR.use_cassette("github/unavailable") { Release.refresh }
      assert_equal refreshed.map(&:tag), Release.published.map(&:tag)
    end
  end

  test "a downloaded release asset is fetched from GitHub once, then read from the cache" do
    with_memory_cache do
      bytes = VCR.use_cassette("github/releases") do
        VCR.use_cassette("github/firmware") { Release.download("dev-1765", "skyblip-go-dev-1765.signed.bin") }
      end

      cached = Release.download("dev-1765", "skyblip-go-dev-1765.signed.bin")

      assert_equal Encoding::BINARY, cached.encoding
      assert_equal bytes, cached
    end
  end

  test "an invalid GitHub release list is not cached" do
    with_memory_cache do
      stub_request(:get, Release::API_URL).to_return(status: 200, body: "not json")

      assert_raises(Release::Unavailable) { Release.published }
      assert_nil Rails.cache.read(Release::RELEASES_CACHE_KEY)
    end
  end

  test "production schedules a recurring refresh of the release list" do
    recurring = YAML.safe_load(ERB.new(Rails.root.join("config/recurring.yml").read).result).fetch("production")
    task = recurring.fetch("refresh_releases")

    assert_equal "Release.refresh", task.fetch("command")
    assert Fugit.parse(task.fetch("schedule")), "Expected a valid schedule"
  end
end
