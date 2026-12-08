require "test_helper"

class Admin::ActivationCapsControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    patch admin_activation_cap_path, params: { activation_cap: { new_units_per_day: 500 } }

    assert_response :forbidden
    assert_equal 50, Unit.daily_cap
  end

  test "an admin changes the caps on new units from the units page" do
    sign_in_as users(:francois)

    get admin_units_path
    assert_select "#settings" do
      assert_select "div", text: /Units activated a day\s*50 5 from one network/
      assert_select "div", text: /New units reported a day\s*100 20 from one network/
      assert_select "a[href=?]", edit_admin_activation_cap_path
    end

    patch admin_activation_cap_path, params: { activation_cap: { new_units_per_day: 120, new_units_per_network_per_day: 8,
      reported_units_per_day: 400, reported_units_per_network_per_day: 40 } }
    assert_redirected_to admin_units_path
    assert_equal [ 120, 8, 400, 40 ], Activation::Cap.current.values_at(*Activation::Cap::LIMITS)
  end

  test "a cap that is not a whole number above zero is said, and kept as it was" do
    sign_in_as users(:francois)

    patch admin_activation_cap_path, params: { activation_cap: { new_units_per_day: 0 } }

    assert_response :unprocessable_content
    assert_select "[role=alert]", text: /greater than 0/
    assert_equal 50, Unit.daily_cap
  end
end
