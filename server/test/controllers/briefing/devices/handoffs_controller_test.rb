require "test_helper"

class Briefing::Devices::HandoffsControllerTest < ActionDispatch::IntegrationTest
  test "serves an SVG QR code pointing at the device page" do
    get briefing_device_handoff_path("go-000003")

    assert_response :success
    assert_equal "image/svg+xml", response.media_type
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/devices/go-000003"), response.body
  end

  test "a Bravo's code points at its page, and a skyPost's at its station page" do
    get "/briefing/devices/bravo-3f2a/handoff"
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/devices/bravo-3f2a"), response.body

    get "/briefing/devices/post-00012a/handoff"
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/skypost/stations/post-00012a"), response.body
  end

  test "rejects an invalid device slug, and one whose unit has no address yet" do
    %w[not-a-device activate-go-3f2a activate-post-3f2a].each do |slug|
      get "/briefing/devices/#{slug}/handoff"

      assert_response :not_found
    end
  end
end
