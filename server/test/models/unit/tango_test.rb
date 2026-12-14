require "test_helper"

class Unit::TangoTest < ActiveSupport::TestCase
  setup { freeze_time }

  test "a Go and a Bravo that name each other form one Tango, read on both sides" do
    go = unit("go", 0x5afe, paired: 0x3a3a)
    bravo = unit("bravo", 0x3a3a, paired: 0x5afe)

    tangos = Unit::Tango.all
    assert_equal [ [ go, bravo ] ], tangos.map { [ it.go, it.bravo ] }
    assert tangos.first.both_sides?
    assert_equal bravo, go.partner
  end

  test "a side that names a partner never read, or read before the claim, still forms a Tango on one side" do
    unit("go", 0x5afe, paired: 0x3a3a)
    unit("go", 0x1111, paired: 0x2222)
    unit("bravo", 0x2222, paired: nil, at: 2.hours.ago)

    tangos = Unit::Tango.all
    assert_equal [ [ 0x5afe, 0x3a3a ], [ 0x1111, 0x2222 ] ], tangos.map(&:tags)
    assert_equal [ nil, "bravo-2222" ], tangos.map { it.bravo&.slug }
    assert_not tangos.any?(&:both_sides?)
  end

  test "a Bravo that still names a Go the Go left later forms no Tango" do
    unit("go", 0x5afe, paired: 0x4444)
    unit("bravo", 0x3a3a, paired: 0x5afe, at: 2.hours.ago)
    unit("bravo", 0x4444, paired: 0x5afe)

    assert_equal [ [ 0x5afe, 0x4444 ] ], Unit::Tango.all.map(&:tags)
  end

  test "a Tango is inferred only while no read side names its partner, and the summary counts each kind" do
    unit("go", 0x5afe, paired: 0x3a3a, source: "inferred")
    unit("bravo", 0x3a3a, paired: 0x5afe, source: "inferred")
    unit("go", 0x1111, paired: 0x2222)
    unit("bravo", 0x2222, paired: 0x1111, source: "inferred")
    unit("go", 0x6666, paired: 0x7777)
    unit("bravo", 0x8888, paired: nil)

    assert_equal({ count: 3, read_on_both_sides: 0, read_on_one_side: 2, inferred: 1 }, Unit::Tango.summary.except(:gos, :bravos))
  end

  private
    def unit(product, tag, paired:, source: "read", at: 1.hour.ago)
      Unit.create!(device_id: SecureRandom.hex(8), product:, bluetooth_tag: tag).tap do
        it.record_pairing(paired, source:, at:)
      end
    end
end
