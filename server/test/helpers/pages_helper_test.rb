require "test_helper"

class PagesHelperTest < ActionView::TestCase
  test "an offer link names the store it opens, in a new tab marked sponsored" do
    link = Nokogiri::HTML5.fragment(offer_link("£52", "https://link.amazon/B02Dnj0kb")).at("a")

    assert_equal "£52 Amazon", link.text
    assert_equal "offer-price", link["class"]
    assert_equal [ "_blank", "sponsored" ], [ link["target"], link["rel"] ]
    assert_equal "Seeed Studio", Nokogiri::HTML5.fragment(offer_link("$55.95", "https://www.seeedstudio.com/x1.html?a=1")).at(".offer-store").text
  end

  test "an offer link to a store it does not know fails rather than name no store" do
    assert_raises(KeyError) { offer_link("€10", "https://example.com/t-echo") }
  end
end
