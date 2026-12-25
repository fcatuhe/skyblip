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
end
