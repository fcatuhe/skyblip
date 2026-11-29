require "test_helper"

class Activation::CapTest < ActiveSupport::TestCase
  test "starts at 50 units activated a day, 5 from a network, 100 reported a day and 20 from a network, in one row" do
    cap = Activation::Cap.current
    assert_equal [ 50, 5, 100, 20 ], cap.values_at(*Activation::Cap::LIMITS)
    assert_equal Activation::Cap.current, Activation::Cap.current
    assert_equal 1, Activation::Cap.count
  end

  test "takes a whole number of units above zero for each cap, and the database refuses zero on its own" do
    cap = Activation::Cap.current

    Activation::Cap::LIMITS.each do |limit|
      [ 0, -1, 2.5, nil ].each { assert_not cap.update(limit => it), "#{limit} #{it.inspect}" }
      cap.reload
      assert_raises(ActiveRecord::StatementInvalid, limit) { cap.update_column(limit, 0) }
    end
  end

  test "each cap changed is an event with its limit, before, after, and the admin who made it" do
    Current.session = users(:francois).sessions.create!

    assert_event_reported "activation_cap.changed", payload: { limit: "new_units_per_day", from: 50, to: 80, by_id: users(:francois).id } do
      assert_event_reported "activation_cap.changed", payload: { limit: "reported_units_per_day", from: 100, to: 300, by_id: users(:francois).id } do
        Activation::Cap.current.update!(new_units_per_day: 80, reported_units_per_day: 300)
      end
    end
  end
end
