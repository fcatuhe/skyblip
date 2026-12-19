require "test_helper"
require_relative "../test_helpers/analytics_test_helper"
require_relative "../test_helpers/maxmind_database_file"

class AnalyticsTrackingTest < ActionDispatch::IntegrationTest
  include AnalyticsTestHelper

  SAFARI = "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"
  BORDEAUX = { "country" => { "iso_code" => "FR", "names" => { "en" => "France", "fr" => "France" } },
               "subdivisions" => [ { "iso_code" => "NAQ", "names" => { "en" => "Nouvelle-Aquitaine" } } ],
               "city" => { "names" => { "en" => "Bordeaux" } } }.freeze

  setup do
    clear_analytics
    Ahoy.api_only = false
  end

  teardown { Ahoy.api_only = true }

  test "a page served and viewed in a browser becomes a computed visit" do
    perform_enqueued_jobs do
      get page_path(slug: "go"), headers: { "User-Agent" => SAFARI }
      post "/hoy/events", params: { events: [ { name: "$view", properties: { page: "/features" }, time: Time.current.to_f } ] }.to_json,
                          headers: { "User-Agent" => SAFARI, "Content-Type" => "application/json",
                                     "Ahoy-Visit" => cookies[:ahoy_visit], "Ahoy-Visitor" => cookies[:ahoy_visitor] }
    end

    visit = Analytics::Visit.sole
    assert_equal [ "/features" ], visit.page_paths
    assert visit.non_user?
    assert visit.section_public?
    assert_equal "content/pages", visit.ahoy_visit.events.find_by!(name: "pages#show").properties["controller"]
  end

  test "a visit keeps its agent and what it names, and neither its address nor its coordinates" do
    get page_path(slug: "go"), headers: { "User-Agent" => SAFARI, "REMOTE_ADDR" => "203.0.113.8" }

    visit = Ahoy::Visit.sole
    assert_equal [ "Safari", "Mac", "Desktop" ], [ visit.browser, visit.os, visit.device_type ]
    assert_equal SAFARI, visit.user_agent
    assert_not visit.has_attribute?(:ip)
    assert_not visit.has_attribute?(:latitude)
  end

  test "a visit keeps the place the GeoLite database gives its address" do
    with_geolite_database(place: BORDEAUX) do
      get page_path(slug: "go"), headers: { "User-Agent" => SAFARI, "REMOTE_ADDR" => "203.0.113.8" }
    end

    visit = Ahoy::Visit.sole
    assert_equal [ "France", "FR", "Nouvelle-Aquitaine", "Bordeaux" ], [ visit.country, visit.country_code, visit.region, visit.city ]
  end

  test "a visit from an address the GeoLite database does not know keeps no place" do
    with_geolite_database(place: BORDEAUX) do
      get page_path(slug: "go"), headers: { "User-Agent" => SAFARI, "REMOTE_ADDR" => "10.0.0.8" }
    end

    visit = Ahoy::Visit.sole
    assert_equal [ nil, nil, nil, nil ], [ visit.country, visit.country_code, visit.region, visit.city ]
  end

  test "the tracking script loads only where tracking is on" do
    get root_path
    assert_select "script[type=module]", text: /ahoy-module/

    Ahoy.api_only = true
    get root_path
    assert_select "script[type=module]", text: /ahoy-module/, count: 0
  end

  test "a turbo prefetch is not a visit to the page" do
    get page_path(slug: "go"), headers: { "User-Agent" => SAFARI, "X-Sec-Purpose" => "prefetch" }

    assert_empty Ahoy::Event.all
  end

  test "an event whose page is not a path is dropped" do
    get page_path(slug: "go"), headers: { "User-Agent" => SAFARI }
    post "/hoy/events", params: { events: [ { name: "$view", properties: { page: [ "/features" ] } }, { name: "$click", properties: "text" } ] }.to_json,
                        headers: { "User-Agent" => SAFARI, "Content-Type" => "application/json",
                                   "Ahoy-Visit" => cookies[:ahoy_visit], "Ahoy-Visitor" => cookies[:ahoy_visitor] }

    assert_equal [ "pages#show" ], Ahoy::Event.pluck(:name)
  end

  test "a stranger gets 120 event posts a minute, then a 429 that says when to come back, while visits stay open" do
    tokens = { "Ahoy-Visit" => SecureRandom.uuid, "Ahoy-Visitor" => SecureRandom.uuid }
    headers = tokens.merge("User-Agent" => SAFARI, "Content-Type" => "application/json")
    view = { events: [ { name: "$view", properties: { page: "/features" } } ] }.to_json

    120.times do
      post "/hoy/events", params: view, headers: headers
      assert_response :success
    end

    post "/hoy/events", params: view, headers: headers
    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    post "/hoy/visits", params: { visit_token: tokens["Ahoy-Visit"], visitor_token: tokens["Ahoy-Visitor"] }.to_json, headers: headers
    assert_response :success
  end

  test "a stranger gets 20 visit posts a minute per /56 IPv6 network, while events and another network stay open" do
    headers = { "User-Agent" => SAFARI, "Content-Type" => "application/json" }
    visit_body = -> { { visit_token: SecureRandom.uuid, visitor_token: SecureRandom.uuid }.to_json }

    20.times do |i|
      post "/hoy/visits", params: visit_body.call, headers: headers.merge("REMOTE_ADDR" => "2001:db8:1:#{i + 1}::1")
      assert_response :success
    end

    post "/hoy/visits", params: visit_body.call, headers: headers.merge("REMOTE_ADDR" => "2001:db8:1:ff::9")
    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]

    post "/hoy/events", params: { events: [ { name: "$view", properties: { page: "/features" } } ] }.to_json,
                        headers: headers.merge("REMOTE_ADDR" => "2001:db8:1:ff::9",
                                               "Ahoy-Visit" => SecureRandom.uuid, "Ahoy-Visitor" => SecureRandom.uuid)
    assert_response :success

    post "/hoy/visits", params: visit_body.call, headers: headers.merge("REMOTE_ADDR" => "2001:db8:1:100::1")
    assert_response :success
  end

  test "IPv4 and IPv4-mapped IPv6 addresses share one analytics rate-limit budget" do
    headers = { "User-Agent" => SAFARI, "Content-Type" => "application/json" }
    visit_body = -> { { visit_token: SecureRandom.uuid, visitor_token: SecureRandom.uuid }.to_json }

    20.times do
      post "/hoy/visits", params: visit_body.call, headers: headers.merge("REMOTE_ADDR" => "203.0.113.8")
      assert_response :success
    end

    post "/hoy/visits", params: visit_body.call, headers: headers.merge("REMOTE_ADDR" => "::ffff:203.0.113.8")
    assert_response :too_many_requests
  end

  test "a firmware download sets no cookie" do
    VCR.use_cassette("github/releases") do
      VCR.use_cassette("github/firmware") { get "/releases/dev-1765/skyblip-go-dev-1765.signed.bin", headers: { "User-Agent" => SAFARI } }
    end

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
  end

  test "the visitor cookie lives 13 months from the latest visit" do
    get page_path(slug: "go"), headers: { "User-Agent" => SAFARI }
    visitor = cookies[:ahoy_visitor]
    assert_match(/ahoy_visitor=#{visitor};.*expires=#{13.months.from_now.utc.strftime("%a, %d %b %Y")}/i, response.headers["Set-Cookie"].to_s)

    travel 1.month do
      cookies.delete(:ahoy_visit)
      get page_path(slug: "about"), headers: { "User-Agent" => SAFARI }
      assert_match(/ahoy_visitor=#{visitor};.*expires=#{13.months.from_now.utc.strftime("%a, %d %b %Y")}/i, response.headers["Set-Cookie"].to_s)
    end
  end

  private
    def with_geolite_database(place:)
      path = Pathname.new(Dir.mktmpdir).join("GeoLite2-City.mmdb")
      MaxmindDatabaseFile.write(path, build_epoch: 0, place:)
      configured = Rails.configuration.x.geolite_city_database
      Rails.configuration.x.geolite_city_database = path
      Maxmind::GeoliteCityDatabase.instance_variable_set(:@reader, nil)
      yield
    ensure
      Rails.configuration.x.geolite_city_database = configured
      Maxmind::GeoliteCityDatabase.instance_variable_set(:@reader, nil)
      FileUtils.remove_entry(path.dirname)
    end
end
