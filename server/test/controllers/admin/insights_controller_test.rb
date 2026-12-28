require "test_helper"

class Admin::InsightsControllerTest < ActionDispatch::IntegrationTest
  test "sends a visitor to sign-in and forbids a user who is not an admin" do
    get admin_insights_path
    assert_redirected_to new_session_path

    sign_in_as users(:amelie)
    get admin_insights_path
    assert_response :forbidden
  end

  test "shows the numbers for the period against the one before" do
    sign_in_as users(:francois)
    Event.create! name: "device.connected", context: { device: "go-00012a", browser: "01AZ018Z" }, occurred_at: 1.day.ago

    get admin_insights_path(days: 30)

    assert_response :success
    assert_select "a[aria-current=page]", text: "30 days"
    assert_select "h2", text: "Stranded"
    assert_select ".admin-table tbody td.admin-number", minimum: 2
  end
end
