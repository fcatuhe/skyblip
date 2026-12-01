require "test_helper"
require_relative "../../test_helpers/analytics_test_helper"

class Analytics::VisitorTest < ActiveSupport::TestCase
  include AnalyticsTestHelper

  def setup
    clear_analytics

    @visit_one = create_visit("visit-one", "visitor-1",
      user_id: 10,
      started_at: Time.zone.parse("2026-02-01 10:00:00"),
      landing_page: "/home",
      referring_domain: "google.com",
      country: "France",
      region: "Ile-de-France",
      city: "Paris",
      browser: "Chrome",
      os: "macOS",
      device_type: "Desktop")

    @visit_two = create_visit("visit-two", "visitor-1",
      user_id: 10,
      started_at: Time.zone.parse("2026-02-02 11:00:00"),
      landing_page: "/pricing",
      referrer: "https://example.com",
      country: "France",
      region: "Auvergne-Rhone-Alpes",
      city: "Lyon",
      browser: "Firefox",
      os: "Windows",
      device_type: "Desktop")

    create_event(@visit_one, "$view", offset: 1.minute, properties: { "page" => "/home", "utm_campaign" => "winter" })
    create_event(@visit_one, "signup", offset: 2.minutes, properties: { "plan" => "pro" })
    create_pageview(@visit_two, "/pricing", offset: 1.minute)

    compute_all
  end

  test "metrics include visits views events and duration" do
    visitor = Analytics::Visitor.new(visitor_token: "visitor-1")
    metrics = visitor.metrics

    assert_equal 2, metrics[:visits]
    assert_equal 2, metrics[:views]
    assert_equal 1, metrics[:events]
    assert_equal 60, metrics[:visit_duration]
  end

  test "pagehide computes visible duration from first event" do
    create_event(@visit_one, "$pagehide", offset: 5.minutes, properties: { "page" => "/home" })
    compute_all

    visitor = Analytics::Visitor.new(visitor_token: "visitor-1")

    assert_equal 240, visitor.metrics[:visit_duration]
  end

  test "metadata reflects latest visit" do
    visitor = Analytics::Visitor.new(visitor_token: "visitor-1")
    metadata = visitor.metadata

    assert_equal [ 10 ], metadata[:all_user_ids]
    assert_equal "google.com", metadata[:referrer]
    assert_equal "France", metadata[:country]
    assert_equal "Lyon", metadata[:city]
    assert_equal "Firefox", metadata[:browser]
    assert_equal "Windows", metadata[:os]
  end

  test "metadata referrer defaults to Direct" do
    @visit_one.update!(referring_domain: nil)
    visitor = Analytics::Visitor.new(visitor_token: "visitor-1")

    assert_equal "Direct", visitor.metadata[:referrer]
  end

  test "metadata names every user the visitor signed in as" do
    auth_first = create_visit("visit-auth-first", "visitor-mixed", user_id: 30, started_at: Time.zone.parse("2026-02-01 09:00:00"))
    auth_second = create_visit("visit-auth-second", "visitor-mixed", user_id: 20, started_at: Time.zone.parse("2026-02-01 12:00:00"))
    create_pageview(auth_first, "/home", offset: 1.minute)
    create_pageview(auth_second, "/dashboard", offset: 1.minute)
    compute_all

    visitor = Analytics::Visitor.new(visitor_token: "visitor-mixed")

    assert_equal [ 20, 30 ], visitor.metadata[:all_user_ids].sort
  end

  test "all visits are included regardless of date" do
    outside_visit = create_visit("visit-outside", "visitor-1", started_at: Time.zone.parse("2026-02-10 10:00:00"), landing_page: "/late")
    create_pageview(outside_visit, "/late", offset: 1.minute)
    compute_all

    assert_equal 3, Analytics::Visitor.new(visitor_token: "visitor-1").metrics[:visits]
  end

  test "invalid source falls back to browser" do
    visitor = Analytics::Visitor.new(visitor_token: "visitor-1", source: "bogus")

    assert_equal "browser", visitor.source
  end

  test "timeline includes events with type and properties" do
    visitor = Analytics::Visitor.new(visitor_token: "visitor-1", source: "all")
    entries = visitor.timeline.groups.flat_map { it[:events] }
    event_types = entries.map(&:type)

    assert_includes event_types, "$view"
    assert_includes event_types, "signup"
  end

  test "timeline browser source excludes server events" do
    entries = Analytics::Visitor.new(visitor_token: "visitor-1").timeline.groups.flat_map { it[:events] }

    assert entries.none? { it.type == "signup" }
  end

  test "timeline server source excludes browser events" do
    entries = Analytics::Visitor.new(visitor_token: "visitor-1", source: "server").timeline.groups.flat_map { it[:events] }

    assert entries.none? { it.type.to_s.start_with?("$") }
    assert entries.any? { it.type == "signup" }
  end

  test "timeline includes session start and end markers" do
    entries = Analytics::Visitor.new(visitor_token: "visitor-1", source: "all").timeline.groups.flat_map { it[:events] }
    types = entries.map(&:type)

    assert_includes types, :session_start
    assert_includes types, :session_end
  end

  test "timeline groups events by date" do
    visitor = Analytics::Visitor.new(visitor_token: "visitor-1", source: "all")
    dates = visitor.timeline.groups.map { it[:date] }

    assert_includes dates, Date.parse("2026-02-01")
    assert_includes dates, Date.parse("2026-02-02")
  end

  test "duration computation with visibility events" do
    create_event(@visit_one, "$visibilitychange", offset: 3.minutes, properties: { "page" => "/home", "state" => "hidden" })
    create_event(@visit_one, "$visibilitychange", offset: 5.minutes, properties: { "page" => "/home", "state" => "visible" })
    create_event(@visit_one, "$pagehide", offset: 7.minutes, properties: { "page" => "/home" })
    compute_all

    assert_equal 240, Analytics::Visitor.new(visitor_token: "visitor-1").metrics[:visit_duration]
  end
end
