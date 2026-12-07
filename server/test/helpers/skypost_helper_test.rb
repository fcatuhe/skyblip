require "test_helper"

class SkypostHelperTest < ActionView::TestCase
  test "waves fade from the logo's near arc to its far arc" do
    assert_equal [ 0.65, 0.48, 0.3 ], 3.times.map { skypost_wave_opacity(it, 3) }
  end

  test "a single wave keeps the near opacity" do
    assert_equal 0.65, skypost_wave_opacity(0, 1)
  end
end
