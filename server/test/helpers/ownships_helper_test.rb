require "test_helper"

class OwnshipsHelperTest < ActionView::TestCase
  test "a source links its addresses, a comma inside one included, and keeps the words around them" do
    html = ownship_source("https://en.wikipedia.org/wiki/A:_b,_c, span 11.23 m, after http://x.fr/plan.jpg")

    assert_dom_equal '<a target="_blank" rel="noopener" href="https://en.wikipedia.org/wiki/A:_b,_c">https://en.wikipedia.org/wiki/A:_b,_c</a>, span 11.23 m, after <a target="_blank" rel="noopener" href="http://x.fr/plan.jpg">http://x.fr/plan.jpg</a>', html
  end

  test "a planform path draws the whole outline centred on half its length" do
    path = planform_path("light_aircraft", "menestrel")

    assert path.start_with?("M0.0,-2.65 L0.08,-2.6 ")
    assert_includes path, " L-3.9,-1.0 "
    assert path.end_with?("L-0.08,-2.6 L-0.0,-2.65 Z")
  end
end
