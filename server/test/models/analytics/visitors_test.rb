require "test_helper"
require_relative "../../test_helpers/analytics_test_helper"

class Analytics::VisitorsTest < ActiveSupport::TestCase
  include AnalyticsTestHelper

  def setup
    clear_analytics

    @start_on = Date.parse("2026-02-01 00:00:00")
    @end_on = Date.parse("2026-02-02 23:59:59")

    @visit_one = create_visit("visit-one", "visitor-1",
      started_at: Time.zone.parse("2026-02-01 10:00:00"),
      landing_page: "/home",
      referring_domain: "google.com",
      country: "France",
      city: "Paris",
      browser: "Chrome",
      os: "macOS",
      device_type: "Desktop")

    @visit_two = create_visit("visit-two", "visitor-2",
      user_id: 42,
      started_at: Time.zone.parse("2026-02-02 11:00:00"),
      landing_page: "/pricing",
      country: "Germany",
      city: "Berlin",
      browser: "Firefox",
      os: "Windows",
      device_type: "Mobile")

    create_pageview(@visit_one, "/home", offset: 1.minute)
    create_pageview(@visit_one, "/about", offset: 2.minutes)
    create_pageview(@visit_two, "/pricing", offset: 1.minute)

    compute_all
  end

  test "visitors returns summaries sorted by last seen" do
    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on })
    result = visitors.page(1).summaries

    assert_equal 2, result.size
    assert_equal "visitor-2", result.first.visitor_token
    assert_equal "visitor-1", result.second.visitor_token
  end

  test "visitors summary includes correct counts" do
    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on })
    visitor_1 = visitors.page(1).summaries.find { |v| v.visitor_token == "visitor-1" }

    assert_equal 1, visitor_1.visits_count
    assert_equal 2, visitor_1.views_count
    assert_equal 2, visitor_1.latest_views_count
    assert_equal "Chrome", visitor_1.browser
  end

  test "segment user filter shows only authenticated visitors" do
    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on, segment: "user" })
    result = visitors.page(1).summaries

    assert_equal 1, result.size
    assert_equal "visitor-2", result.first.visitor_token
  end

  test "segment non_user filter shows only non-authenticated visitors" do
    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on, segment: "non_user" })
    result = visitors.page(1).summaries

    assert_equal 1, result.size
    assert_equal "visitor-1", result.first.visitor_token
  end

  test "no segment filter includes all visitors" do
    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on })
    result = visitors.page(1).summaries

    assert_equal 2, result.size
  end

  test "browser filter narrows results" do
    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on, browser: "Chrome" })
    result = visitors.page(1).summaries

    assert_equal 1, result.size
    assert_equal "visitor-1", result.first.visitor_token
  end

  test "multiple filters combine additively" do
    visitors = Analytics::Visitors.new(filter_params: {
      start_on: @start_on,
      end_on: @end_on,
      country: "France",
      browser: "Chrome"
    })
    result = visitors.page(1).summaries

    assert_equal 1, result.size
    assert_equal "visitor-1", result.first.visitor_token
  end

  test "contradictory filters return empty results" do
    visitors = Analytics::Visitors.new(filter_params: {
      start_on: @start_on,
      end_on: @end_on,
      country: "France",
      browser: "Firefox"
    })
    result = visitors.page(1).summaries

    assert_empty result
  end

  test "latest session fields come from the most recent visit, totals from every visit of the visitor" do
    old_visit = create_visit("visit-latest-old", "visitor-latest",
      started_at: Time.zone.parse("2026-02-01 10:00:00"),
      country: "France",
      city: "Zurich",
      browser: "Chrome",
      os: "Windows")
    create_pageview(old_visit, "/zzz", offset: 1.minute)
    create_pageview(old_visit, "/yyy", offset: 2.minutes)

    new_visit = create_visit("visit-latest-new", "visitor-latest",
      started_at: Time.zone.parse("2026-02-02 10:00:00"),
      country: "Germany",
      city: "Berlin",
      browser: "Safari",
      os: "iOS")
    create_pageview(new_visit, "/aaa", offset: 1.minute)

    compute_all

    summary = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on })
      .page(1).summaries
      .find { |visitor| visitor.visitor_token == "visitor-latest" }

    assert_equal [ 1, 0 ], [ summary.latest_views_count, summary.latest_visit_duration ]
    assert_equal [ 2, 3, 60 ], [ summary.visits_count, summary.views_count, summary.visit_duration ]
    assert_equal "Safari", summary.browser
    assert_equal "iOS", summary.os
    assert_equal "/aaa", summary.last_entry_path
  end

  test "user_id is resolved even when authenticated visit is outside the time window" do
    create_visit("visit-auth-old", "visitor-1",
      user_id: 99,
      started_at: Time.zone.parse("2026-01-15 10:00:00"),
      country: "France",
      browser: "Chrome",
      os: "macOS")

    compute_all

    visitors = Analytics::Visitors.new(filter_params: { start_on: @start_on, end_on: @end_on })
    visitor_1 = visitors.page(1).summaries.find { |v| v.visitor_token == "visitor-1" }

    assert_equal 99, visitor_1.user_id
  end
end
