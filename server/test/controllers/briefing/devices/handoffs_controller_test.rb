require "test_helper"

class Briefing::Devices::HandoffsControllerTest < ActionDispatch::IntegrationTest
  test "serves an SVG QR code pointing at the device page" do
    get briefing_device_handoff_path("go-000003")

    assert_response :success
    assert_equal "image/svg+xml", response.media_type
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/devices/go-000003"), response.body
  end

  test "rejects an invalid device slug" do
    get "/briefing/devices/not-a-device/handoff"

    assert_response :not_found
  end
end
