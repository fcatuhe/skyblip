require "test_helper"

class AdminHelperTest < ActionView::TestCase
  include EventsHelper

  setup { travel_to Time.utc(2026, 12, 8, 16, 24, 31) }

  test "a status reads as a chip in its tone" do
    assert_dom_equal %(<span class="admin-status admin-status--warn">pending</span>), admin_status("pending", :warn)
  end

  test "a status in a tone the chips do not have is refused" do
    assert_raises(ArgumentError) { admin_status("pending", :orange) }
  end

  test "a time this year reads as its day and minute, and keeps the full UTC time for a reader who hovers it" do
    assert_dom_equal %(<time datetime="2026-12-08T16:24:31Z" title="2026-12-08 16:24:31 UTC">Dec 8, 16:24</time>), admin_time(Time.current)
    assert_dom_equal %(<time datetime="2026-12-08T16:24:31Z" title="2026-12-08 16:24:31 UTC">Dec 8, 16:24:31</time>), admin_time(Time.current, seconds: true)
  end

  test "a time of another year reads as its date alone" do
    assert_dom_equal %(<time datetime="2025-11-28T09:05:00Z" title="2025-11-28 09:05:00 UTC">Nov 28, 2025</time>), admin_time(Time.utc(2025, 11, 28, 9, 5))
    assert_dom_equal %(<time datetime="2027-01-08T09:05:00Z" title="2027-01-08 09:05:00 UTC">Jan 8, 2027</time>), admin_time(Time.utc(2027, 1, 8, 9, 5), seconds: true)
  end

  test "what was seen over several days reads as a range of days, and over one day as that day" do
    assert_equal "Nov 28 to Dec 8", strip_tags(admin_seen(Time.utc(2026, 11, 28, 9), Time.current))
    assert_equal "Dec 28, 2025 to Jan 3", strip_tags(admin_seen(Time.utc(2025, 12, 28, 9), Time.utc(2026, 1, 3, 9)))
    assert_equal "Dec 8", strip_tags(admin_seen(Time.current - 2.hours, Time.current))
  end

  test "a device name links to its unit, and stays plain when no single unit bears it" do
    assert_dom_equal %(<a class="mono" href="#{admin_unit_path(units(:bound))}">go-000001</a>), admin_device_link("go-000001")
    assert_dom_equal %(<span class="mono">go-00012a</span>), admin_device_link("go-00012a")
    assert_nil admin_device_link(nil)
  end

  test "a support code reads in two groups of four and links to its browser's events" do
    assert_dom_equal %(<a class="mono" href="#{admin_events_path(browser: "01AZ018Z")}">01AZ-018Z</a>), admin_support_link("01AZ018Z")
    assert_nil admin_support_link(nil)
  end

  test "form errors render an alert list only when a record has errors" do
    valid = User.new
    assert_nil admin_form_errors(valid)

    invalid = User.new
    invalid.errors.add(:email, "can't be blank")
    assert_dom_equal %(<ul class="admin-flash admin-flash--alert" role="alert"><li>Email can&#39;t be blank</li></ul>),
      admin_form_errors(invalid)
  end
end
