require "test_helper"

class Admin::Errors::ResolutionsControllerTest < ActionDispatch::IntegrationTest
  setup do
    sign_in_as users(:francois)
    Rails.error.report RuntimeError.new("the challenge expired"), handled: true
    @error = Event::Error.since(1.day.ago).sole
  end

  test "an admin resolves an error, which leaves the list for the resolved ones" do
    post admin_error_resolution_path(@error.fingerprint)

    assert_redirected_to admin_error_path(@error.fingerprint)
    follow_redirect!
    assert_select "button", text: "Reopen"
    assert_select "dd .admin-status--muted", text: "resolved"

    get admin_errors_path
    assert_select "p", text: "Nothing broke in the last 7 days that is not resolved."
    assert_select "h2", text: "Resolved"
    assert_select "tbody .admin-status--muted", text: "resolved"
  end

  test "an admin reopens a resolved error" do
    @error.resolve(by: users(:francois))

    assert_event_reported "error.reopened", payload: { fingerprint: @error.fingerprint, by_id: users(:francois).id } do
      delete admin_error_resolution_path(@error.fingerprint)
    end

    follow_redirect!
    assert_select "button", text: "Resolve"
    assert_select ".admin-status", text: "resolved", count: 0
  end

  test "sends a visitor to sign-in and forbids a user who is not an admin" do
    delete session_path
    post admin_error_resolution_path(@error.fingerprint)
    assert_redirected_to new_session_path

    delete admin_error_resolution_path(@error.fingerprint)
    assert_redirected_to new_session_path

    sign_in_as users(:amelie)
    post admin_error_resolution_path(@error.fingerprint)
    assert_response :forbidden
    assert_not Event::Error.find_by(fingerprint: @error.fingerprint).resolved?

    @error.resolve(by: users(:francois))
    delete admin_error_resolution_path(@error.fingerprint)
    assert_response :forbidden
    assert Event::Error.find_by(fingerprint: @error.fingerprint).resolved?
  end

  test "an unknown error cannot be resolved" do
    post admin_error_resolution_path("ffffffffffffffff")

    assert_response :not_found
  end
end
