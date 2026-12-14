require "test_helper"

class Admin::EventsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    get admin_events_path

    assert_response :forbidden
  end

  test "lists the catalog with what each event says, and how often it happened" do
    sign_in_as users(:francois)
    Event.create! name: "device.connected", context: { device: "go-00012a" }, occurred_at: 1.hour.ago

    get admin_events_path

    assert_response :success
    assert_select "th a", text: "device.connected"
    assert_select "tr:not(.admin-unseen) th a", text: "device.connected"
    assert_select ".table-scroll:not(.admin-table)", count: 0
    assert_select ".admin-table tr:has(th a[href*=?]) td.admin-number", "device.connected", text: "1"
  end

  test "a support code narrows the events to that browser's, oldest first" do
    sign_in_as users(:francois)
    Event.create! name: "device.noticed", payload: { key: "link_lost" }, context: { browser: "01AZ018Z", device: "go-00012a" }, occurred_at: 2.minutes.ago
    Event.create! name: "device.connected", context: { browser: "01AZ018Z", device: "go-00012a" }, occurred_at: 1.minute.ago
    Event.create! name: "device.connected", context: { browser: "XXXXXXXX" }, occurred_at: 1.minute.ago

    get admin_events_path(browser: "01az-018z")

    assert_select ".admin-events tbody tr", count: 2
    assert_select ".admin-events tbody tr:first-child th", text: "device.noticed"
    assert_select ".admin-events-facts", text: /key=link_lost/
  end

  test "an event links its device to the unit and its support code to the browser's events" do
    sign_in_as users(:francois)
    Event.create! name: "device.connected", context: { browser: "01AZ018Z", device: "go-000001" }, occurred_at: Time.utc(2026, 12, 8, 16, 24, 31)

    get admin_events_path(name: "device.connected")

    assert_select ".admin-events td a[href=?]", admin_unit_path(units(:bound)), text: "go-000001"
    assert_select ".admin-events td a[href=?]", admin_events_path(device: "go-000001"), text: "filter"
    assert_select ".admin-events td a[href=?]", admin_events_path(browser: "01AZ018Z"), text: "01AZ-018Z"
    assert_select ".admin-events td time[datetime=?]", "2026-12-08T16:24:31Z"
  end
end
