require "test_helper"

class PagesHelperTest < ActionView::TestCase
  test "an offer link names the store it opens, in a new tab marked sponsored" do
    link = Nokogiri::HTML5.fragment(offer_link("£50", "https://link.amazon/B01TUjcCX")).at("a")

    assert_equal "£50 Amazon", link.text
    assert_equal "offer-price", link["class"]
    assert_equal [ "_blank", "sponsored" ], [ link["target"], link["rel"] ]
    assert_equal "Seeed Studio", Nokogiri::HTML5.fragment(offer_link("$55.95", "https://www.seeedstudio.com/x1.html?a=1")).at(".offer-store").text
  end

  test "an offer link to a store it does not know fails rather than name no store" do
    assert_raises(KeyError) { offer_link("€10", "https://example.com/t-echo") }
  end

  test "a table wider than a phone labels each cell with its column, and spanning cells carry none" do
    table = Nokogiri::HTML5.fragment(stack_wide_tables(<<~HTML)).at("table")
      <table class="prose">
        <thead><tr><th>Mode</th><th>Mechanism</th><th>How often</th></tr></thead>
        <tbody>
          <tr><th>Antenna masking</th><td>Carbon, metal or the engine blocks a sector around you</td><td>Common</td></tr>
          <tr><th>Terrain</th><td colspan="2">A ridge cuts the direct path</td></tr>
        </tbody>
      </table>
    HTML

    assert_equal %w[prose stacked], table.classes
    assert_equal [ "Mechanism", "How often", nil ], table.css("td").map { it["data-label"] }
  end

  test "a table that fits a phone stays as written" do
    html = "<table><thead><tr><th>Step</th><th>Seconds</th></tr></thead><tbody><tr><th>See it</th><td>0.1</td></tr></tbody></table>"

    assert_equal html, stack_wide_tables(html)
  end

  test "outbound links open in a new tab while site, relative, and mail links stay in place" do
    html = <<~HTML
      <a href="https://www.skydemon.aero/">SkyDemon</a>
      <a href="http://forums.skydemon.aero/Topic1.aspx">Forum</a>
      <a href="https://s.click.aliexpress.com/e/abc" target="_blank" rel="sponsored">Part</a>
      <a href="https://skyblip.eu/activate">Activate</a>
      <a href="https://www.skyblip.eu/guides">Guides</a>
      <a href="/go">Go</a>
      <a href="#table">Table</a>
      <a href="mailto:contact@skyblip.eu">Email</a>
    HTML

    links = Nokogiri::HTML5.fragment(open_outbound_links(html)).css("a")

    assert_equal [ "_blank", "noopener" ], [ links[0]["target"], links[0]["rel"] ]
    assert_equal [ "_blank", "noopener" ], [ links[1]["target"], links[1]["rel"] ]
    assert_equal [ "_blank", "sponsored" ], [ links[2]["target"], links[2]["rel"] ]
    links[3..].each do |link|
      assert_nil link["target"], link.to_html
      assert_nil link["rel"], link.to_html
    end
  end
end
