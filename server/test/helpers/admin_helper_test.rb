require "test_helper"

class AdminHelperTest < ActionView::TestCase
  test "a status reads as a chip in its tone" do
    assert_dom_equal %(<span class="admin-status admin-status--warn">pending</span>), admin_status("pending", :warn)
  end

  test "a status in a tone the chips do not have is refused" do
    assert_raises(ArgumentError) { admin_status("pending", :orange) }
  end
end
