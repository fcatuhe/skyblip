require "test_helper"

class Unit::PanelTest < ActiveSupport::TestCase
  FIRMWARE_PANELS = Rails.root.join("../firmware/hardware/parts/ssd1681/panel.h")

  test "a panel reads its VCOM byte apart, and its ID with that byte read as 00" do
    panel = Unit::Panel.new("002840201000400100000000000000000000000000")

    assert_equal "28", panel.vcom
    assert_equal "000040201000400100000000000000000000000000", panel.id
    assert_equal "UNLISTED", panel.lot
  end

  test "a panel signed CA FE in 0x2E is CAFE whatever its other bytes and its VCOM" do
    assert_equal "CAFE", Unit::Panel.new("0008040000004000000000CAFE001681021301006E").lot
    assert_equal "CAFE", Unit::Panel.new("0000040000004000000000cafe001681006701008e").lot
  end

  test "every lot the firmware lists is named, at any VCOM" do
    lots = FIRMWARE_PANELS.read.scan(/constexpr PanelId k\w+\{(.*?)true\};/m).map do |(bytes)|
      bytes.scan(/0x\h{2}|\b\d+\b/).map { format("%02x", Integer(it)) }.join
    end

    assert_equal 6, lots.size
    lots.each do |bytes|
      assert_not_equal "UNLISTED", Unit::Panel.new(bytes).lot, bytes
      assert_equal Unit::Panel.new(bytes).lot, Unit::Panel.new(bytes.dup.tap { it[2, 2] = "50" }).lot
    end
  end
end
