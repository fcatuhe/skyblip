require "test_helper"

class Unit::PairingInferenceTest < ActiveSupport::TestCase
  setup { freeze_time }

  test "a pairing the app saw pairs the Go with the Bravo armed just before, in a browser that read more than one Go" do
    go, other, bravo = unit("go", 0x1111, serial: 5), unit("go", 0x1212, serial: 6), unit("bravo", 0x2222)
    read "AAAAAAAA", go, other, bravo, at: 3.hours.ago
    noticed "AAAAAAAA", bravo, "pair_armed", at: 2.hours.ago - 1.second
    noticed "AAAAAAAA", go, "paired", at: 2.hours.ago

    infer

    assert_equal [ 0x2222, "inferred", 2.hours.ago ], [ go.reload.paired_tag, go.pairing_source, go.pairing_seen_at ]
    assert_equal [ 0x1111, "inferred" ], [ bravo.reload.paired_tag, bravo.pairing_source ]
    assert_nil other.reload.pairing_source
  end

  test "a browser that read one Go, before and after its activation, and one Bravo pairs them, and one that read two Gos pairs none" do
    go, bravo = unit("go", 0x1111), unit("bravo", 0x2222)
    read "BBBBBBBB", go, bravo, at: 3.hours.ago
    go.update!(serial: 7)
    read "BBBBBBBB", go, at: 2.hours.ago
    first, second, third = unit("go", 0x3333), unit("go", 0x4444), unit("bravo", 0x5555)
    read "CCCCCCCC", first, second, third, at: 2.hours.ago

    infer

    assert_equal [ [ 0x2222, "inferred" ], [ 0x1111, "inferred" ] ], [ go.reload, bravo.reload ].map { [ it.paired_tag, it.pairing_source ] }
    assert_equal [ nil, nil, nil ], [ first, second, third ].map { it.reload.pairing_source }
  end

  test "a later read in a browser that set up an old Tango does not undo a pairing the app saw after it" do
    go, old, new = unit("go", 0x1111, serial: 11), unit("bravo", 0x2222), unit("bravo", 0x3333)
    read "FFFFFFFF", go, old, at: 10.days.ago
    read "GGGGGGGG", go, new, at: 5.days.ago
    noticed "GGGGGGGG", go, "paired", at: 5.days.ago
    read "FFFFFFFF", go, at: 1.day.ago

    infer

    assert_equal [ 0x3333, 5.days.ago ], [ go.reload.paired_tag, go.pairing_seen_at ]
    assert_equal [ nil, 0x1111 ], [ old.reload.paired_tag, new.reload.paired_tag ]
  end

  test "a Bravo paired with another Go later leaves the first unpaired, and no inference replaces a pairing a unit told" do
    left, go, bravo, told = unit("go", 0x1111, serial: 8), unit("go", 0x1212, serial: 9), unit("bravo", 0x2222), unit("go", 0x3333, serial: 10)
    told.record_pairing(nil, source: "read", at: 4.hours.ago)
    read "DDDDDDDD", left, go, bravo, told, at: 4.hours.ago
    noticed "DDDDDDDD", left, "paired", at: 3.hours.ago
    noticed "DDDDDDDD", go, "paired", at: 2.hours.ago
    read "EEEEEEEE", told, unit("bravo", 0x4444), at: 1.hour.ago

    infer

    assert_equal [ nil, "inferred", 2.hours.ago ], [ left.reload.paired_tag, left.pairing_source, left.pairing_seen_at ]
    assert_equal [ [ 0x1212, 0x2222 ] ], Unit::Tango.all.map(&:tags)
    assert_equal [ nil, "read" ], [ told.reload.paired_tag, told.pairing_source ]
    assert_nil Unit.find_by!(bluetooth_tag: 0x4444).pairing_source
  end

  private
    def infer = Unit::PairingInference.new.record

    def unit(product, tag, serial: nil) = Unit.create!(device_id: SecureRandom.hex(8), product:, bluetooth_tag: tag, serial:)

    def read(browser, *units, at:)
      units.each do |unit|
        event "device.read", browser, unit, { device_id: unit.device_id, product: unit.product, bluetooth_tag: unit.bluetooth_tag }, at:
      end
    end

    def noticed(browser, unit, key, at:) = event("device.noticed", browser, unit, { key:, during: "pair" }, at:)

    def event(name, browser, unit, payload, at:)
      Event.create!(uuid: SecureRandom.uuid, name:, payload:, context: { browser:, device: unit.slug }, occurred_at: at)
    end
end
