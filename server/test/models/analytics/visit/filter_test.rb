require "test_helper"
require_relative "../../../test_helpers/analytics_test_helper"

class Analytics::Visit::FilterTest < ActiveSupport::TestCase
  include AnalyticsTestHelper

  setup { clear_analytics }

  test "returns Analytics::Visit relation" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/home" ])

    result = filtered

    assert_kind_of ActiveRecord::Relation, result
    assert_equal Analytics::Visit, result.model
  end

  test "date range narrows visits" do
    create_computed_visit("visit-1", "visitor-1", started_at: Time.zone.parse("2026-01-10 10:00:00"), pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", started_at: Time.zone.parse("2026-01-20 10:00:00"), pages: [ "/home" ])

    assert_equal 1, filtered(start_on: Date.parse("2026-01-15")).count
  end

  test "browser filter" do
    create_computed_visit("visit-1", "visitor-1", browser: "Chrome", pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", browser: "Firefox", pages: [ "/home" ])

    assert_equal 1, filtered(browser: "Chrome").count
  end

  test "country filter" do
    create_computed_visit("visit-1", "visitor-1", country: "France", pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", country: "Germany", pages: [ "/home" ])

    assert_equal 1, filtered(country: "France").count
  end

  test "entry filter" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/home", "/about" ])
    create_computed_visit("visit-2", "visitor-2", pages: [ "/pricing" ])

    assert_equal 1, filtered(entry: "/home").count
  end

  test "outbound filter keeps the visits that clicked the link out" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/buy" ])
    create_computed_visit("visit-2", "visitor-2", pages: [ "/buy" ])
    clicked = Ahoy::Visit.find_by!(visit_token: "visit-1")
    create_event(clicked, "$click", offset: 2.minutes, properties: { "page" => "/buy", "href" => "https://link.amazon/B00EaKI0W" })

    assert_equal [ clicked.id ], filtered(outbound: "https://link.amazon/B00EaKI0W").pluck(:ahoy_visit_id)
    assert_equal 0, filtered(outbound: "https://link.amazon/B05es09aX").count
  end

  test "activation filter keeps the visits that activated a unit, the ones tracked before units were named among them" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/briefing/activate" ])
    create_computed_visit("visit-2", "visitor-2", pages: [ "/briefing/activate" ])
    create_computed_visit("visit-3", "visitor-3", pages: [ "/briefing/activate" ])
    named, unnamed = Ahoy::Visit.where(visit_token: %w[visit-1 visit-2]).order(:visit_token)
    create_event(named, "unit_activated", offset: 2.minutes, properties: { "unit_id" => 4 })
    create_event(unnamed, "registrations#create", offset: 2.minutes, properties: { "controller" => "activation/registrations", "action" => "create" })

    assert_equal [ named.id, unnamed.id ].sort, filtered(activation: "activated").pluck(:ahoy_visit_id).sort
    assert_equal 0, filtered(activation: "anything else").count
  end

  test "unknown entry matches visits with nil or blank entry path" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", events: [ "$pagehide" ])

    assert_equal 1, filtered(entry: "unknown").count
  end

  test "unknown exit matches visits with nil or blank exit path" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", events: [ "$pagehide" ])

    assert_equal 1, filtered(exit: "unknown").count
  end

  test "unknown path matches visits with no page paths" do
    create_computed_visit("visit-1", "visitor-1", pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", events: [ "$pagehide" ])

    assert_equal 1, filtered(path: "unknown").count
  end

  test "ahoy and analytics filters combine" do
    create_computed_visit("visit-1", "visitor-1", browser: "Chrome", pages: [ "/home" ])
    create_computed_visit("visit-2", "visitor-2", browser: "Firefox", pages: [ "/pricing" ])

    assert_equal 1, filtered(browser: "Chrome", entry: "/home").count
    assert_equal 0, filtered(browser: "Chrome", entry: "/pricing").count
  end

  private
    def filtered(**params)
      defaults = { start_on: Date.parse("2026-01-01"), end_on: Date.parse("2026-01-31") }
      Analytics::Visit.filtered(defaults.merge(params))
    end

    def create_computed_visit(token, visitor_token, pages: [], events: [], **attrs)
      visit = create_visit(token, visitor_token, **attrs)
      pages.each.with_index(1) { |path, minutes| create_pageview(visit, path, offset: minutes.minutes) }
      events.each.with_index(pages.size + 1) { |name, minutes| create_event(visit, name, offset: minutes.minutes, properties: { "page" => "/home" }) }
      Analytics::Visit.compute_now(visit)
    end
end
