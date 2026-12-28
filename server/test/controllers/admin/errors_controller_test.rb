require "test_helper"

class Admin::ErrorsControllerTest < ActionDispatch::IntegrationTest
  setup { sign_in_as users(:francois) }

  test "lists what broke on the server and in browsers, grouped by fingerprint" do
    2.times { Rails.error.report RuntimeError.new("the challenge expired"), handled: true }
    Event.create! name: "browser.failed", payload: { error: "TypeError", message: "x is undefined", fingerprint: "0123456789abcdef" }, occurred_at: 1.minute.ago

    get admin_errors_path

    assert_response :success
    assert_select "tbody tr", count: 2
    assert_select "tbody th a", text: "RuntimeError"
    assert_select "tbody th a", text: "TypeError"
    assert_select ".table-scroll:not(.admin-table)", count: 0
    assert_select "tbody th .admin-status--warn", text: "new", count: 2
    assert_select ".admin-table tr:has(th a[href*=?]) td.admin-number", "/admin/errors/", text: "2"
  end

  test "an error shows where it was raised and its latest occurrences" do
    Rails.error.report RuntimeError.new("the challenge expired"), handled: true
    error = Event::Error.since(1.day.ago).sole

    get admin_error_path(error.fingerprint)

    assert_select "h1", text: "RuntimeError"
    assert_select "dt", text: "Seen"
    assert_select "dd time[datetime=?]", error.first_at.utc.iso8601
    assert_select ".admin-frames"
    assert_select ".admin-events tbody tr", count: 1
  end

  test "an error that happened again since it was resolved is listed as reopened" do
    expire_challenge
    Event::Error.since(1.day.ago).sole.resolve(by: users(:francois))

    travel 1.minute do
      expire_challenge
      get admin_errors_path
    end

    assert_select "tbody tr", count: 1
    assert_select "tbody .admin-status--alert", text: "reopened"
    assert_select "h2", text: "Resolved", count: 0
  end

  test "an unknown error is not found" do
    get admin_error_path("ffffffffffffffff")

    assert_response :not_found
  end

  test "sends a visitor to sign-in and forbids a user who is not an admin" do
    expire_challenge
    error = Event::Error.since(1.day.ago).sole

    delete session_path
    get admin_errors_path
    assert_redirected_to new_session_path

    get admin_error_path(error.fingerprint)
    assert_redirected_to new_session_path

    sign_in_as users(:amelie)
    get admin_errors_path
    assert_response :forbidden

    get admin_error_path(error.fingerprint)
    assert_response :forbidden
  end

  private
    def expire_challenge = Rails.error.report(RuntimeError.new("the challenge expired"), handled: true)
end
