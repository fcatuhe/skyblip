require "test_helper"

class Briefing::Skypost::MetarsControllerTest < ActionDispatch::IntegrationTest
  test "rate limits METAR lookups to 30 a minute with a JSON error and Retry-After" do
    30.times do
      get briefing_skypost_metar_path(lat: "0", lon: "0", format: :json)
      assert_response :not_found
    end

    get briefing_skypost_metar_path(lat: "0", lon: "0", format: :json)

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
    assert_equal({ "error" => "rate_limited" }, response.parsed_body)
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    30.times do |index|
      get briefing_skypost_metar_path(lat: "0", lon: "0", format: :json),
        env: { "REMOTE_ADDR" => "2001:db8:1:#{index.to_s(16)}::1" }
      assert_response :not_found
    end

    get briefing_skypost_metar_path(lat: "0", lon: "0", format: :json),
      env: { "REMOTE_ADDR" => "2001:db8:1:ff::9" }

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
    assert_equal({ "error" => "rate_limited" }, response.parsed_body)

    get briefing_skypost_metar_path(lat: "0", lon: "0", format: :json),
      env: { "REMOTE_ADDR" => "2001:db8:1:100::1" }
    assert_response :not_found
  end

  test "rejects nested hash and array coordinate params as bad request" do
    [ "/briefing/skypost/metar?lat[a]=1&lon=0", "/briefing/skypost/metar?lat[]=44.8&lon[]=-0.7" ].each do |path|
      get path
      assert_response :bad_request
      assert_equal({ "error" => "invalid_coordinates" }, response.parsed_body)
    end
  end

  test "a publicly cached METAR answer sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    travel_to Time.utc(2026, 12, 26, 0, 30, 0) do
      Rails.cache.clear
      vcr("met_no/bordeaux") do
        get briefing_skypost_metar_path(lat: "44.8283", lon: "-0.7156", format: :json),
          headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }
      end
    end

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end
end
