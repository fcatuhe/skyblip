require "test_helper"

class Admin::Units::BetaControllerTest < ActionDispatch::IntegrationTest
  test "forbids a user who is not an admin" do
    sign_in_as users(:amelie)

    post admin_unit_beta_path(units(:bound))

    assert_response :forbidden
    assert_not units(:bound).reload.beta?
  end

  test "puts a unit in the beta, then takes it out" do
    sign_in_as users(:francois)

    post admin_unit_beta_path(units(:bound))
    assert_redirected_to admin_unit_path(units(:bound))
    assert units(:bound).reload.beta?

    delete admin_unit_beta_path(units(:bound))
    assert_redirected_to admin_unit_path(units(:bound))
    assert_not units(:bound).reload.beta?
  end

  test "the unit page says whether the unit is in the beta, with the button that changes it" do
    sign_in_as users(:francois)

    get admin_unit_path(units(:bound))
    assert_select "form[action='#{admin_unit_beta_path(units(:bound))}'] button", text: "Put in the beta"

    units(:bound).enroll_in_beta
    get admin_unit_path(units(:bound))
    assert_select "form[action='#{admin_unit_beta_path(units(:bound))}'] input[name=_method][value=delete]"
    assert_select "button", text: "Take out of the beta"
  end
end
