require "test_helper"

class Unit::BetaTest < ActiveSupport::TestCase
  test "only a unit an admin put in the beta is in it, by its slug" do
    units(:bound).enroll_in_beta

    assert Unit.in_beta?("go-000001")
    assert_not Unit.in_beta?("go-000002")
    assert_not Unit.in_beta?(nil)

    units(:bound).withdraw_from_beta
    assert_not Unit.in_beta?("go-000001")
  end

  test "a Bravo is found by its slug too" do
    units(:bravo).enroll_in_beta

    assert Unit.in_beta?("bravo-3f2a")
  end

  test "the choice leaves when the unit was last seen alone, and names the admin who made it" do
    Current.session = users(:francois).sessions.create!
    unit = units(:bound)
    seen = unit.updated_at

    assert_event_reported "unit.beta_chosen", payload: { unit_id: unit.id, device: "go-000001", beta: true, by_id: users(:francois).id } do
      unit.enroll_in_beta
    end
    assert_equal seen, unit.reload.updated_at
  end
end
