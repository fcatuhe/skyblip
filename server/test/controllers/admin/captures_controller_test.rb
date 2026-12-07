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
  end

  test "a screen test is listed with the score and what its pilot saw on each way" do
    Capture.create!(device: "go-00012a", profile: "screen", scores: { "stock" => "grey", "held" => "black" },
      observations: { "held" => { "first" => "faint", "greyed" => "no", "note" => "Darker each time." } }, body: capture_body(profile: "screen"))

    get admin_captures_path

    assert_select "tbody tr td", text: %(stock grey; held black, first faint, greyed no, "Darker each time.")
  end

  test "a screen test that stopped early is listed with how it ended and the last way the device showed" do
    Capture.create!(device: "go-00012a", profile: "screen", scores: { "stock" => "grey" },
      body: capture_body(profile: "screen", screen_test: { outcome: "alarm", step: "held", variants: 1 }))

    get admin_captures_path

    assert_select "tbody tr td", text: "alarm at held; stock grey"
  end

  test "a download sends the gzipped capture, and says who read it" do
    capture = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))

    get admin_capture_path(capture)

    assert_response :success
    assert_equal capture.body, response.body
    assert_match "go-00012a-1785628800.ndjson.gz", response.headers["Content-Disposition"]
    assert_equal users(:francois).id, Event.find_by!(name: "capture.downloaded").payload["by_id"]
  end
end
