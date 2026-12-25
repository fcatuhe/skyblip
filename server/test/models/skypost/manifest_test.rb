require "test_helper"

class Skypost::ManifestTest < ActiveSupport::TestCase
  test "factory binaries stay out of OTA and only match their own build" do
    factory = "skypost-1.0.0.factory.bin"
    signed = "skypost-1.0.0.signed.bin"
    other = "skypost-1.0.1.signed.bin"
    release = Release.new(
      "tag_name" => "v1.0.0", "name" => "", "prerelease" => false, "body" => "",
      "created_at" => "2026-12-25T00:00:00Z",
      "assets" => [ factory, signed, other, "go.factory.bin" ].map { |file| { "name" => file } }
    )

    assert_equal [ factory ], release.skypost_factory_files
    assert_equal [ [ release, factory ] ], Release.skypost_factory_shelf([ release ])
    assert_equal [ signed, other ], release.skypost_firmware_files
    assert_match Release::FILE, factory
    manifest = Skypost::Manifest.new(Release.skypost_shelf([ release ]), url_for_asset: ->(_release, file) { file })
    first, second = manifest.as_json[:releases]
    assert_equal factory, first[:factory_file]
    assert_not second.key?(:factory_file)
  end

  test "skypost_factory picks stable over newer beta, main dev, and branch releases, then falls back to main dev" do
    release = ->(tag, created_at, prerelease: true) do
      Release.new(
        "tag_name" => tag, "name" => "", "prerelease" => prerelease, "body" => "",
        "created_at" => created_at,
        "assets" => [ { "name" => "skypost-#{tag}.factory.bin" } ]
      )
    end
    branch = release.call("dev-4003-feat-x", "2026-12-28T00:00:00Z")
    beta = release.call("v1.0.1-beta.1", "2026-12-27T00:00:00Z")
    main_dev = release.call("dev-4001", "2026-12-26T00:00:00Z")
    stable = release.call("v1.0.0", "2026-12-25T00:00:00Z", prerelease: false)

    assert_equal [ stable, "skypost-v1.0.0.factory.bin" ], Release.skypost_factory([ branch, beta, main_dev, stable ])
    assert_equal [ main_dev, "skypost-dev-4001.factory.bin" ], Release.skypost_factory([ branch, beta, main_dev ])
    assert_nil Release.skypost_factory([ branch, beta ])
  end
end
