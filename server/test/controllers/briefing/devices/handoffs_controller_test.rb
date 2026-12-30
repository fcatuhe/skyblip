require "test_helper"

class Briefing::Devices::HandoffsControllerTest < ActionDispatch::IntegrationTest
  test "serves an SVG QR code pointing at the device page" do
    get briefing_device_handoff_path("go-000003")

    assert_response :success
    assert_equal "image/svg+xml", response.media_type
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/devices/go-000003"), response.body
  end

  test "a Bravo's and a skyPost's code each point at their page" do
    get "/briefing/devices/bravo-3f2a/handoff"
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/devices/bravo-3f2a"), response.body

    get "/briefing/devices/post-00012a/handoff"
    assert_equal Briefing::Handoff.code("http://www.example.com/briefing/devices/post-00012a"), response.body
  end

  test "rejects an invalid device slug, an oversized slug, and one whose unit has no address yet" do
    [ "not-a-device", "activate-go-3f2a", "activate-post-3f2a", "go-#{"a" * 9}", "go-#{"a" * 1300}", "post-#{"a" * 9}" ].each do |slug|
      get "/briefing/devices/#{slug}/handoff"

      assert_response :not_found, slug
    end

    get "/briefing/devices/go-#{"a" * 9}"
    assert_response :not_found

    get "/briefing/skypost/stations/post-#{"a" * 9}"
    assert_response :not_found
  end

  test "rate limits device handoff QR codes to 60 a minute with Retry-After" do
    60.times do
      get briefing_device_handoff_path("go-000003")
      assert_response :success
    end

    get briefing_device_handoff_path("go-000003")

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    60.times do |index|
      get briefing_device_handoff_path("go-000003"),
        env: { "REMOTE_ADDR" => "2001:db8:5:#{index.to_s(16)}::1" }
      assert_response :success
    end

    get briefing_device_handoff_path("go-000003"),
      env: { "REMOTE_ADDR" => "2001:db8:5:ff::9" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    get briefing_device_handoff_path("go-000003"),
      env: { "REMOTE_ADDR" => "2001:db8:5:100::1" }
    assert_response :success
  end

  test "a publicly cached device handoff code sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    get briefing_device_handoff_path("go-000003"),
      headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end
end
