require "application_system_test_case"

class Admin::UnitsTest < ApplicationSystemTestCase
  include AdminSystemTestHelper

  setup do
    Unit::Key.create!(unit: units(:contested), public_key: unit_keys(:bound_active).public_key, status: "pending", release: true, version: "0.3.0+1200", server_key_id: "890026b1")
    sign_in_on_the_page
  end

  teardown { page.current_window.resize_to(*ApplicationSystemTestCase::SCREEN_SIZE) }

  test "a unit page never scrolls sideways, on a wide screen or a phone, even with a full key open" do
    [ [ 1280, 900 ], [ 390, 800 ] ].each do |width, height|
      page.current_window.resize_to(width, height)
      visit admin_unit_path(units(:contested))
      assert_selector "h1", text: "go-000002"
      assert_no_sideways_scroll "the unit page at #{width} px"

      all("details.admin-key summary").each(&:click)
      assert_selector "details.admin-key code", text: unit_keys(:contested_pending).public_key
      assert_no_sideways_scroll "the unit page at #{width} px with its keys open"
    end
  end

  test "the units list never scrolls sideways, on a wide screen or a phone, with its panels and settings" do
    units(:bound).record_panel("002840201000400100000000000000000000000000")

    [ [ 1280, 900 ], [ 390, 800 ] ].each do |width, height|
      page.current_window.resize_to(width, height)
      visit admin_units_path
      assert_selector "#panels td", text: "000040201000400100000000000000000000000000"
      assert_no_sideways_scroll "the units list at #{width} px"

      find("#settings details.admin-key summary").click
      assert_selector "#settings details.admin-key code"
      assert_no_sideways_scroll "the units list at #{width} px with the server key open"
    end
  end
end
