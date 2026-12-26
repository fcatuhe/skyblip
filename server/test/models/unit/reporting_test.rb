require "test_helper"

class Unit::ReportingTest < ActiveSupport::TestCase
  DEVICE_ID = "0a0b0c0d0e0f1011"

  setup { freeze_time }

  test "a unit a browser reads for the first time is recorded with no serial, under the identity it stated" do
    hear read(product: "go", variant: "plus", bluetooth_tag: 0x3f2a)

    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal [ nil, "activate-go-3f2a", "go", "plus" ], [ unit.serial, unit.slug, unit.product, unit.variant ]
    assert_equal [ [ "0.3.0+1234", true, "plus", "read" ] ], unit.firmwares.pluck(:version, :release, :variant, :source)
    assert_equal 2.hours.ago, unit.created_at
  end

  test "a read from today's Briefing names track, bootloader and channel, and one from before names none and still counts" do
    hear read(at: 3.hours.ago, track: "release")
    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal [ "release", nil ], [ unit.latest_firmware.track, unit.latest_firmware.bootloader ]
    assert_nil unit.channel

    hear read(at: 2.hours.ago, track: "beta", bootloader: "development", channel: "beta", channel_from: "unit")
    assert_equal [ [ "0.3.0+1234", "beta", "development" ] ], unit.firmwares.pluck(:version, :track, :bootloader)
    assert_equal [ "beta", "unit" ], [ unit.reload.channel, unit.channel_from ]
  end

  test "a read heard after the statement that followed it still names the stretch's track and bootloader" do
    unit = units(:bound)
    unit.attest_firmware(version: "0.4.0+1400", release: true, product: "go", variant: "plus")

    hear read(device_id: unit.device_id, product: "go", variant: "plus", version: "0.4.0+1400", at: 1.second.ago,
      track: "release", bootloader: "development")
    assert_equal [ "attested", "release", "development" ], unit.latest_firmware.reload.slice(:source, :track, :bootloader).values
  end

  test "an older read heard last leaves the track and bootloader of the newest read" do
    hear read(at: 1.hour.ago, track: "release", bootloader: "production"),
      read(at: 2.hours.ago, track: "release", bootloader: "development")

    firmware = Unit.find_by!(device_id: DEVICE_ID).latest_firmware
    assert_equal [ "production", 1.hour.ago ], [ firmware.bootloader, firmware.read_at ]
  end

  test "a read of another version older than the stretch's last read opens no stretch" do
    hear read(at: 3.hours.ago), read(at: 1.hour.ago), read(version: "0.4.0+1400", at: 2.hours.ago)

    assert_equal [ "0.3.0+1234" ], Unit.find_by!(device_id: DEVICE_ID).firmwares.pluck(:version)
  end

  test "a channel the pilot chooses is recorded at once, held by the unit or kept by the browser" do
    hear read
    unit = Unit.find_by!(device_id: DEVICE_ID)

    hear entry("device.channel_chosen", device_id: DEVICE_ID, from: "release", to: "beta", held: true)
    assert_equal [ "beta", "unit" ], [ unit.reload.channel, unit.channel_from ]

    hear entry("device.channel_chosen", device_id: DEVICE_ID, from: "beta", to: "development", held: false),
      entry("device.channel_chosen", device_id: DEVICE_ID, from: "development", to: "nightly", held: true)
    assert_equal [ "development", "browser" ], [ unit.reload.channel, unit.channel_from ]
  end

  test "a read heard after the statement that followed it still names the unit's channel" do
    unit = units(:bound)
    unit.attest_firmware(version: "0.4.0+1400", release: true, product: "go", variant: "plus")

    hear read(device_id: unit.device_id, product: "go", variant: "plus", version: "0.4.0+1400", at: 1.second.ago,
      channel: "beta", channel_from: "unit")
    assert_equal [ "beta", "unit" ], [ unit.reload.channel, unit.channel_from ]
  end

  test "a read that changes the channel leaves the next read its channel and the time it was seen" do
    hear read(at: 3.hours.ago, channel: "release", channel_from: "unit"), read(at: 2.hours.ago, channel: "beta", channel_from: "unit")

    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal [ "beta", 2.hours.ago ], [ unit.channel, unit.updated_at ]
  end

  test "the channel the newest choice or read states stands, whatever order they are heard in" do
    hear read(at: 3.hours.ago)
    unit = Unit.find_by!(device_id: DEVICE_ID)

    hear entry("device.channel_chosen", at: 30.minutes.ago, device_id: DEVICE_ID, from: "beta", to: "development", held: true),
      entry("device.channel_chosen", at: 1.hour.ago, device_id: DEVICE_ID, from: "beta", to: "release", held: false),
      read(at: 90.minutes.ago, channel: "beta", channel_from: "unit")
    assert_equal [ "development", "unit" ], [ unit.reload.channel, unit.channel_from ]
  end

  test "a read names the unit's panel, with every VCOM byte it took, and a new panel starts its own" do
    hear read(at: 3.hours.ago, panel: "000040201000400100000000000000000000000000"),
      read(at: 2.hours.ago, panel: "002840201000400100000000000000000000000000"),
      read(at: 1.hour.ago, panel: "002840201000400100000000000000000000000000")
    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal [ "000040201000400100000000000000000000000000", [ "00", "28" ] ], [ unit.panel, unit.panel_vcoms ]
    assert_equal 1.hour.ago, unit.updated_at

    hear read(panel: "0008040000004000000000cafe001681021301006e")
    assert_equal [ "CAFE", [ "08" ] ], [ unit.reload.panel_lot, unit.panel_vcoms ]
  end

  test "a unit read paired records the tag it holds, read unpaired records none, and a read posted late changes neither" do
    hear read(at: 3.hours.ago), pairing(at: 3.hours.ago, paired: true, paired_tag: 0x5afe)
    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal [ 0x5afe, "read", 3.hours.ago ], [ unit.paired_tag, unit.pairing_source, unit.pairing_seen_at ]

    hear pairing(at: 1.hour.ago, paired: false), pairing(at: 2.hours.ago, paired: true, paired_tag: 0x1b2c)
    assert_equal [ nil, "read", 1.hour.ago ], [ unit.reload.paired_tag, unit.pairing_source, unit.pairing_seen_at ]
  end

  test "a pairing read replaces one inferred, and one that states no valid tag, or a unit never read, is not heard" do
    hear read
    unit = Unit.find_by!(device_id: DEVICE_ID)
    unit.record_pairing(0x1b2c, source: "inferred", at: 1.hour.ago)

    hear pairing(paired: true), pairing(paired: true, paired_tag: 0x10000), pairing(paired_tag: 0x5afe),
      pairing(device_id: "0a0b0c0d0e0f1012", paired: true, paired_tag: 0x5afe)
    assert_equal [ 0x1b2c, "inferred" ], [ unit.reload.paired_tag, unit.pairing_source ]

    hear pairing(at: 2.hours.ago, paired: true, paired_tag: 0x5afe)
    assert_equal [ 0x5afe, "read" ], [ unit.reload.paired_tag, unit.pairing_source ]
    assert_nil Unit.find_by(device_id: "0a0b0c0d0e0f1012")
  end

  test "a read that names an unknown track or channel, or a panel that is not 21 bytes, is not heard" do
    hear read(track: "nightly"), read(channel: "nightly"), read(panel: "0028402010"), read(panel: "zz" * 21)

    assert_nil Unit.find_by(device_id: DEVICE_ID)
  end

  test "a read on the same firmware extends its stretch, and a new version opens another" do
    hear read(at: 3.hours.ago)
    hear read(at: 2.hours.ago)
    hear read(version: "0.4.0+1400", at: 1.hour.ago)

    stretches = Unit.find_by!(device_id: DEVICE_ID).firmwares.newest_first
    assert_equal [ "0.4.0+1400", "0.3.0+1234" ], stretches.pluck(:version)
    assert_equal [ 3.hours.ago, 2.hours.ago ], [ stretches.last.created_at, stretches.last.updated_at ]
  end

  test "a stretch moves from read to installed to attested, and a later read leaves it attested" do
    hear read(version: "0.4.0+1400", at: 2.hours.ago),
      entry("device.installed", device_id: DEVICE_ID, from: "0.3.0+1234", to: "0.4.0+1400", lasted_ms: 41_000)
    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal [ "installed", "0.3.0+1234", 41_000 ], unit.latest_firmware.slice(:source, :from_version, :lasted_ms).values

    unit.attest_firmware(version: "0.4.0+1400", release: true, product: "bravo", variant: "standard")
    hear read(version: "0.4.0+1400")

    assert_equal [ [ "0.4.0+1400", "attested", "standard" ] ], unit.firmwares.pluck(:version, :source, :variant)
  end

  test "a statement that names no variant opens its own stretch over a read one, and a later read fills no variant in it" do
    hear read(variant: "plus", at: 2.hours.ago)
    unit = Unit.find_by!(device_id: DEVICE_ID)

    unit.attest_firmware(version: "0.3.0+1234", release: true)
    hear read(variant: "plus", at: 1.hour.ago)
    assert_equal [ [ "attested", nil ], [ "read", "plus" ] ], unit.firmwares.newest_first.pluck(:source, :variant)

    unit.attest_firmware(version: "0.3.0+1234", release: true, product: "go", variant: "plus")
    assert_equal [ "attested", "plus" ], unit.latest_firmware.reload.slice(:source, :variant).values
  end

  test "a browser changes neither the product nor the variant an activated unit signed" do
    unit = units(:bound)
    unit.attest_firmware(version: "0.3.0+1300", release: true, product: "go", variant: "plus")

    assert_no_event_reported "unit.variant_changed" do
      hear read(device_id: unit.device_id, product: "bravo", variant: "standard", version: "0.3.0+1300")
    end
    assert_equal [ "go", "plus" ], [ unit.reload.product, unit.variant ]
  end

  test "a unit activated before registrations named its tag takes the first tag a read states, and keeps it" do
    unit = units(:contested)

    hear read(device_id: unit.device_id, product: "go", bluetooth_tag: 0x9e54, at: 3.hours.ago)
    hear read(device_id: unit.device_id, product: "go", bluetooth_tag: 0x1b2c)
    hear read(device_id: units(:bound).device_id, product: "go", bluetooth_tag: 0x1b2c)

    assert_equal [ 0x9e54, "go-000002" ], [ unit.reload.bluetooth_tag, unit.slug ]
    assert_equal 0x3f2a, units(:bound).reload.bluetooth_tag
  end

  test "a journal posted late changes neither the unit's identity nor its firmware history" do
    hear read(variant: "plus", version: "0.4.0+1400", at: 1.hour.ago)
    hear read(variant: "standard", version: "0.3.0+1234", at: 3.hours.ago)

    unit = Unit.find_by!(device_id: DEVICE_ID)
    assert_equal "plus", unit.variant
    assert_equal [ "0.4.0+1400" ], unit.firmwares.pluck(:version)
  end

  test "an install the unit did not come back on marks nothing" do
    hear read, entry("device.installed", device_id: DEVICE_ID, from: "0.3.0+1234", to: "0.4.0+1400")

    assert_equal [ "read" ], Unit.find_by!(device_id: DEVICE_ID).firmwares.pluck(:source)
  end

  test "an install older than the unit's stretch on its version marks nothing" do
    hear read(at: 4.hours.ago), read(version: "0.4.0+1400", at: 3.hours.ago)
    install = entry("device.installed", at: 3.hours.ago, device_id: DEVICE_ID, from: "0.3.0+1234", to: "0.4.0+1400", lasted_ms: 40_000)
    hear install
    hear read(version: "0.5.0+1500", at: 2.hours.ago), read(version: "0.4.0+1400", at: 1.hour.ago)

    hear install

    firmwares = Unit.find_by!(device_id: DEVICE_ID).firmwares.newest_first
    assert_equal [ "0.4.0+1400", "read", nil, nil ], firmwares.first.slice(:version, :source, :from_version, :lasted_ms).values
    assert_equal [ "0.4.0+1400", "installed", "0.3.0+1234", 40_000 ], firmwares.third.slice(:version, :source, :from_version, :lasted_ms).values
  end

  test "a unit read on another variant opens a stretch on it, and the change is journaled" do
    hear read(variant: "plus", at: 2.hours.ago)

    assert_event_reported "unit.variant_changed", payload: { from: "plus", to: "standard", version: "0.4.0+1400", source: "read" } do
      hear read(variant: "standard", version: "0.4.0+1400")
    end
    assert_equal [ "standard", "plus" ], Unit.find_by!(device_id: DEVICE_ID).firmwares.newest_first.pluck(:variant)
  end

  test "an install that claims to have lasted longer than a day is ignored, and the events after it are still heard" do
    hear read(version: "0.4.0+1400", at: 2.hours.ago),
      entry("device.installed", device_id: DEVICE_ID, from: "0.3.0+1234", to: "0.4.0+1400", lasted_ms: 2**63),
      read(version: "0.5.0+1500", at: 1.hour.ago)

    firmwares = Unit.find_by!(device_id: DEVICE_ID).firmwares.newest_first
    assert_equal [ [ "0.5.0+1500", "read", nil ], [ "0.4.0+1400", "read", nil ] ], firmwares.pluck(:version, :source, :lasted_ms)
  end

  test "a report that names no valid identity records nothing" do
    hear read(device_id: "nope"), read(product: "tango"), read(variant: nil), read(bluetooth_tag: 0x10000)

    assert_nil Unit.find_by(device_id: DEVICE_ID)
    assert_equal 3, Unit.count
  end

  test "a unit already known is read again whatever its network, and a network past the cap an admin set records no new unit" do
    Activation::Cap.current.update!(reported_units_per_network_per_day: 3)

    with_memory_cache do
      3.times do |index|
        hear read(device_id: format("%016x", 0xe000 + index)), ip_address: "203.0.113.9"
      end

      assert_no_difference -> { Unit.count } do
        hear read, ip_address: "203.0.113.9"
      end
      hear read(device_id: format("%016x", 0xe000), version: "0.4.0+1400"), ip_address: "203.0.113.9"
      assert_equal 2, Unit.find_by!(device_id: format("%016x", 0xe000)).firmwares.count
    end
  end

  test "past the day's cap of new units an admin set, no network records another, one behind a private address included" do
    Activation::Cap.current.update!(reported_units_per_day: 4)

    with_memory_cache do
      4.times do |index|
        hear read(device_id: format("%016x", 0xe000 + index)), ip_address: index.even? ? nil : "172.18.0.1"
      end

      assert_no_difference -> { Unit.count } do
        hear read, ip_address: "172.18.0.1"
        hear read, ip_address: "203.0.113.10"
      end
      hear read(device_id: format("%016x", 0xe000), version: "0.4.0+1400")
      assert_equal 2, Unit.find_by!(device_id: format("%016x", 0xe000)).firmwares.count
    end
  end

  test "a reported unit is found by its slug, a Go by its address once activated and by its tag before" do
    assert_equal [ units(:bravo) ], Unit.with_slug("bravo-3f2a").to_a
    assert_equal [ units(:bound) ], Unit.with_slug("go-000001").to_a
    hear read(product: "go", bluetooth_tag: 0x3f2a)
    assert_equal [ DEVICE_ID ], Unit.with_slug("activate-go-3f2a").pluck(:device_id)
    assert_empty Unit.with_slug("tango-3f2a")
  end

  test "a Go and a skyPost waiting for activation under one tag are each found by their own slug, and the unqualified one is the Go's" do
    station_id = "0000a0b1c2d33f2a"
    hear read(product: "go", variant: "plus", bluetooth_tag: 0x3f2a),
      read(device_id: station_id, product: "skypost", variant: "deck", bluetooth_tag: 0x3f2a)
    go, station = [ DEVICE_ID, station_id ].map { Unit.find_by!(device_id: it) }

    assert_equal %w[activate-go-3f2a activate-post-3f2a], [ go.slug, station.slug ]
    assert_equal [ go ], Unit.with_slug("activate-go-3f2a").to_a
    assert_equal [ station ], Unit.with_slug("activate-post-3f2a").to_a
    assert_equal [ go ], Unit.with_slug("activate-3f2a").to_a
    assert_equal [ units(:bravo) ], Unit.with_slug("bravo-3f2a").to_a
  end

  test "the unqualified pending slug never finds a skyPost, and no pending slug finds an activated unit" do
    hear read(product: "skypost", variant: "deck", bluetooth_tag: 0x3f2a)
    station = Unit.find_by!(device_id: DEVICE_ID)
    assert_empty Unit.with_slug("activate-3f2a")
    assert_empty Unit.with_slug("activate-go-3f2a")

    station.update!(serial: 0x012a, activated_at: Time.current)
    assert_equal "post-00012a", station.slug
    assert_empty Unit.with_slug("activate-post-3f2a")
  end

  test "a unit whose product was never stated takes no product's pending slug" do
    assert_nil Unit.new(device_id: DEVICE_ID, bluetooth_tag: 0x3f2a).slug
  end

  private
    def hear(*events, ip_address: nil) = Unit.hear_now(events.map(&:uuid), ip_address:)

    def read(at: 2.hours.ago, **identity)
      entry("device.read", at:, device_id: DEVICE_ID, product: "bravo", variant: "standard", version: "0.3.0+1234", release: true,
        bluetooth_tag: 0x0abc, **identity)
    end

    def pairing(at: Time.current, **said) = entry("device.pairing_read", at:, device_id: DEVICE_ID, product: "bravo", **said)

    def entry(name, at: Time.current, **payload)
      Event.create!(uuid: SecureRandom.uuid, name:, payload:, occurred_at: at)
    end
end
