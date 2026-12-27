require "test_helper"

class DevicesHelperTest < ActionView::TestCase
  test "the photo widens only on the side a mark writes its word in" do
    assert_equal "0 440 419 493", device_view_box(:go, device_marks(:go, pad: "Pad"))
    assert_equal "-290 440 709 493", device_view_box(:go, device_marks(:go, reset: "RESET"))
    assert_equal "-290 440 909 493", device_view_box(:go, device_marks(:go, reset: "RESET", usb: "USB-C"))
    assert_equal "0 0 440 356", device_view_box(:bravo, device_marks(:bravo, button: "Press", usb: "Plug in"))
    assert_equal "0 0 268 1000", device_view_box(:skypost, [])
    assert_equal "-260 0 528 1000", device_view_box(:skypost, device_marks(:skypost, boot: "Press"))
    assert_equal "-260 0 788 1000", device_view_box(:skypost, device_marks(:skypost, boot: "Hold", reset: "Tap RESET", usb: "Plug in"))
  end

  test "skyPost button spots follow the vertical T-Beam Supreme order RST, PWR, BOOT with USB-C below" do
    spots = DevicesHelper::SPOTS.fetch(:skypost)
    assert_operator spots[:reset].y, :<, spots[:power].y
    assert_operator spots[:power].y, :<, spots[:boot].y
    assert_operator spots[:boot].y, :<, spots[:usb].y
    assert_equal :left, spots[:reset].margin
    assert_equal :left, spots[:power].margin
    assert_equal :left, spots[:boot].margin
    assert_equal :right, spots[:usb].margin
  end

  test "an arrow ends on the contact, its head's base a head's length short of it, and a line to a ring stops outside the ring" do
    reset = device_marks(:go, reset: "RESET").first
    assert_equal [ 6.0, 648.0 ], reset.line_end
    assert_equal "24,648 6.0,657.0 6.0,639.0", reset.head

    button = device_marks(:bravo, button: "Press").first
    assert_in_delta 42, Math.hypot(button.spot.x - button.line_end[0], button.spot.y - button.line_end[1]), 0.2
  end
end
