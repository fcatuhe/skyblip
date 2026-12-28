require "test_helper"

class Admin::CapturesControllerTest < ActionDispatch::IntegrationTest
  setup { sign_in_as users(:francois) }

  test "lists the captures pilots sent, newest first" do
    Capture.create!(device: "go-00012a", profile: "power_run", body: capture_body)
    Capture.create!(device: "bravo-3f2a", profile: "full", body: capture_body(profile: "full"))

    get admin_captures_path

    assert_response :success
    assert_select "tbody tr", count: 2
    assert_select "tbody tr:first-child th a", text: "bravo-3f2a"
    assert_select ".admin-table tbody tr:first-child td.admin-number", text: "2"
  end

  test "a screen test is listed with the score and what its pilot saw on each way" do
    Capture.create!(device: "go-00012a", profile: "screen", scores: { "stock" => "grey", "held" => "black" },
      observations: { "held" => { "first" => "gradient", "trend" => "darker", "white" => "clean", "note" => "Grey on the left." } },
      body: capture_body(profile: "screen"))

    get admin_captures_path

    assert_select "tbody tr td", text: %(stock grey; held black, first gradient, trend darker, white clean, "Grey on the left.")
  end

  test "a screen test stored with the greyed question is listed with it, as its pilot answered" do
    capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "lilygo" => "black" }, body: capture_body(profile: "screen"))
    capture.update_column :observations, { "lilygo" => { "first" => "grey", "greyed" => "yes", "numbers" => "same" } }

    get admin_captures_path

    assert_select "tbody tr td", text: "lilygo black, first grey, greyed yes, numbers same"
  end

  test "a screen test that stopped early is listed with how it ended and the last way the device showed" do
    Capture.create!(device: "go-00012a", profile: "screen", scores: { "stock" => "grey" },
      body: capture_body(profile: "screen", screen_test: { outcome: "alarm", step: "held", variants: 1 }))

    get admin_captures_path

    assert_select "tbody tr td", text: "alarm at held; stock grey"
  end

  test "a screen test is listed with how long one refresh of each loaded table took, per temperature and mode" do
    Capture.create!(device: "go-00012a", profile: "screen", body: capture_body(profile: "screen", panel_loads: timed_panel_loads))

    get admin_captures_path

    assert_select "tbody tr td details summary", text: "mode 1 2600 to 3810 ms, mode 2 500 to 520 ms"
    assert_select "tbody tr td details table thead th", text: "Mode 1"
    assert_select "tbody tr td details table tbody tr" do |rows|
      assert_equal [ [ "-10 C", "3810", "520" ], [ "50 C", "2600", "500" ], [ "sensed 23.1 C", "2900", "500" ] ],
        rows.map { |row| row.element_children.map(&:text) }
    end
  end

  test "a capture links its device to the unit, its support code to the browser's events, and its size to the download" do
    capture = Capture.create!(device: "go-000001", browser: "01AZ018Z", profile: "power_run", body: capture_body)

    get admin_captures_path

    assert_select "tbody th a[href=?]", admin_unit_path(units(:bound)), text: "go-000001"
    assert_select "tbody td a[href=?]", admin_events_path(browser: "01AZ018Z"), text: "01AZ-018Z"
    assert_select "tbody td a[href=?][title=?]", admin_capture_path(capture), capture.filename
  end

  test "a download sends the gzipped capture, and says who read it" do
    capture = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))

    get admin_capture_path(capture)

    assert_response :success
    assert_equal capture.body, response.body
    assert_match "go-00012a-1785628800.ndjson.gz", response.headers["Content-Disposition"]
    assert_equal users(:francois).id, Event.find_by!(name: "capture.downloaded").payload["by_id"]
  end

  test "sends a visitor to sign-in and forbids a user who is not an admin" do
    capture = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))

    delete session_path
    get admin_captures_path
    assert_redirected_to new_session_path

    get admin_capture_path(capture)
    assert_redirected_to new_session_path

    sign_in_as users(:amelie)
    get admin_captures_path
    assert_response :forbidden

    get admin_capture_path(capture)
    assert_response :forbidden
    assert_not Event.exists?(name: "capture.downloaded")
  end
end
