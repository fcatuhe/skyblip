require "test_helper"

class EventsHelperTest < ActionView::TestCase
  include AdminHelper

  test "an insight names what the review computes in words, and keeps a value it counted as it is" do
    html = insight_value(without_bluetooth: 1, without_bluetooth_on: { "Safari on iOS" => 1 })

    assert_includes html, "<dt>Without bluetooth</dt>"
    assert_includes html, "<dt>Safari on iOS</dt>"
  end

  test "an insight shows a time it holds as text the way the admin shows times" do
    travel_to Time.utc(2026, 12, 8, 16, 24)

    html = insight_value(latest: [ { device: "go-00012a", at: "2026-12-06T19:25:26Z" } ], first_at: "2026-11-28T09:05:00Z")

    assert_includes html, %(<time datetime="2026-12-06T19:25:26Z" title="2026-12-06 19:25:26 UTC">Dec 6, 19:25</time>)
    assert_includes html, %(<time datetime="2026-11-28T09:05:00Z")
  end
end
