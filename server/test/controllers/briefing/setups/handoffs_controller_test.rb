require "test_helper"

class Briefing::Setups::HandoffsControllerTest < ActionDispatch::IntegrationTest
  test "the code a computer shows opens the setup on a phone, on the unit it installed" do
    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" }

    assert_response :success
    assert_equal "image/svg+xml", response.media_type
    assert_equal Briefing::Handoff.new(product: "go").code("http://www.example.com/briefing/setup?installed=go&tag=3f2a"), response.body
  end

  test "every product hands off its build, step and intent, and nothing else it was given" do
    { "go" => "activate", "bravo" => "pair", "skypost" => "activate" }.each do |product, intent|
      get "/briefing/setup/handoff", params: { installed: product, tag: "3F2A", build: "0.9.0+4000", stage: "connect", intent:,
        device_id: "0a0b0c0d0e0f1011", wifi_passphrase: "hunter22" }

      assert_response :success
      assert_equal Briefing::Handoff.code("http://www.example.com/briefing/setup?build=0.9.0%2B4000&installed=#{product}&intent=#{intent}&stage=connect&tag=3f2a"), response.body
    end
  end

  test "a code is drawn only for a product" do
    get "/briefing/setup/handoff", params: { installed: "https://evil.example" }

    assert_response :not_found
  end

  test "a publicly cached handoff code sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" },
      headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end

  test "rate limits setup handoff QR codes to 60 a minute with Retry-After" do
    60.times do
      get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" }
      assert_response :success
    end

    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    60.times do |index|
      get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" },
        env: { "REMOTE_ADDR" => "2001:db8:6:#{index.to_s(16)}::1" }
      assert_response :success
    end

    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" },
      env: { "REMOTE_ADDR" => "2001:db8:6:ff::9" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    get "/briefing/setup/handoff", params: { installed: "go", tag: "3F2A" },
      env: { "REMOTE_ADDR" => "2001:db8:6:100::1" }
    assert_response :success
  end
end
