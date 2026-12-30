require "test_helper"

class Briefing::ProductTest < ActiveSupport::TestCase
  VENDOR = Digest::UUID.uuid_v5(Digest::UUID::DNS_NAMESPACE, "skyblip.eu")
  FIRMWARE_NAMES = { "go" => "skyblip_go", "bravo" => "skyblip_bravo", "skypost" => "skypost" }.freeze

  test "every product and variant a unit can be is described once" do
    assert_equal Unit.products.keys, Briefing::Product.codes
    assert_equal Unit.variants.keys, Briefing::Product.all.flat_map(&:variants).uniq
    assert_nil Briefing::Product.find("router")
    assert_nil Briefing::Product.find(nil)
  end

  test "Go and Bravo fly and install as UF2, and skyPost stays on the ground and installs through the ESP ROM" do
    assert_equal({ "go" => %w[airborne uf2], "bravo" => %w[airborne uf2], "skypost" => %w[ground esp_rom] },
      Briefing::Product.all.to_h { [ it.code, [ it.group, it.installer_kind ] ] })
    assert_equal %w[go bravo], Briefing::Product.all.select(&:airborne?).map(&:code)
    assert_equal %w[skypost], Briefing::Product.all.select(&:ground?).map(&:code)
    assert_equal [ %w[uf2 signed], %w[uf2 signed], %w[factory signed] ], Briefing::Product.all.map(&:artifact_kinds)
  end

  test "each product offers only what its hardware does" do
    flags = %i[requires_activation? supports_pairing? supports_aircraft? supports_station_settings? supports_screen_test? supports_wifi_ota?]
    supported = Briefing::Product.all.to_h { |product| [ product.code, flags.select { product.public_send(it) } ] }

    assert_equal %i[requires_activation? supports_pairing? supports_aircraft? supports_screen_test?], supported["go"]
    assert_equal %i[supports_pairing? supports_aircraft?], supported["bravo"]
    assert_equal %i[requires_activation? supports_station_settings? supports_wifi_ota?], supported["skypost"]
  end

  test "each product has a photo, and an image class that is the one its firmware is built with" do
    Briefing::Product.all.each do |product|
      assert DevicesHelper::PHOTOS.key?(product.photo), product.code
      assert_equal Digest::UUID.uuid_v5(VENDOR, FIRMWARE_NAMES.fetch(product.code)).delete("-"), product.image_class
    end
  end

  test "each product's board is the one its firmware is built for" do
    Briefing::Product.all.each do |product|
      cmake = Rails.root.join("../firmware/products", FIRMWARE_NAMES.fetch(product.code), "CMakeLists.txt").read
      assert_equal cmake[/^skyblip_product_board\(([^\/)]+)/, 1], product.board
    end
  end

  test "a slug names its product, pending ones included, and the unqualified pending slug names a Go" do
    { "go-00012a" => "go", "bravo-3f2a" => "bravo", "post-00012a" => "skypost", "activate-go-3f2a" => "go",
      "activate-post-3f2a" => "skypost", "activate-3f2a" => "go" }.each do |slug, code|
      assert_equal code, Briefing::Product.of_slug(slug)&.code, slug
    end
    [ "activate-bravo-3f2a", "activate-router-3f2a", "tango-3f2a", "go-", "go-00012a\nx",
      "go-#{"a" * 9}", "bravo-#{"a" * 9}", "post-#{"a" * 9}", "activate-go-12345", nil ].each { assert_nil Briefing::Product.of_slug(it), it.inspect }
  end

  test "the description Briefing reads is plain JSON" do
    skypost = JSON.parse(Briefing::Product.find("skypost").to_json)

    assert_equal %w[skypost post ground skypost esp_rom], skypost.values_at("code", "slug_prefix", "group", "photo", "installer_kind")
    assert_equal %w[deck], skypost["variants"]
    assert_equal({ "prefixes" => [ "skyPost" ], "pending_suffix" => "skyPost" }, skypost["name_hints"])
    assert_equal [ "t_beam_supreme", 9, 8.megabytes ], skypost["boards"].sole.values_at("code", "chip_id", "flash_bytes")
    assert_equal [ true, false, false, true, false, true ],
      skypost.values_at("requires_activation", "supports_pairing", "supports_aircraft", "supports_station_settings", "supports_screen_test", "supports_wifi_ota")
    assert_equal %w[install activate configure update], skypost["intents"]
  end
end
