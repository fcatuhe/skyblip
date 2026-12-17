require "test_helper"
require_relative "../../test_helpers/analytics_test_helper"

class Briefing::SimulatorBuildsControllerTest < ActionDispatch::IntegrationTest
  include AnalyticsTestHelper
  test "the simulator page does not call GitHub before its frame loads" do
    get "/try"

    assert_response :success
    assert_select "turbo-frame#simulator_build[src]"
  end

  test "the frame offers the simulator of the newest stable release that holds it" do
    VCR.use_cassette("github/simulator") do
      with_config(simulator_build: nil) { get "/briefing/simulator_build" }
    end

    assert_response :success
    assert_select "turbo-frame#simulator_build [role=status]", count: 0
    assert_match "v0.8.1", response.body
  end

  test "the French simulator frame labels the Bravo control in French" do
    VCR.use_cassette("github/simulator") do
      with_config(simulator_build: nil) { get "/briefing/simulator_build", params: { locale: :fr } }
    end

    assert_response :success
    assert_select "label[data-simulator-target=bravoControl]", text: "Avec Bravo (skyBlip Tango)" do
      assert_select "input[type=checkbox][data-action='change->simulator#restart']"
    end
  end

  test "GitHub failure is contained in the simulator frame" do
    VCR.use_cassette("github/unavailable") do
      with_config(simulator_build: nil) { get "/briefing/simulator_build" }
    end

    assert_response :success
    assert_select "turbo-frame#simulator_build [role=status]", text: /could not be loaded/
  end

  test "loading the embedded simulator frame from a public page does not track a briefing visit" do
    clear_analytics
    Ahoy.api_only = false
    safari = "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"

    perform_enqueued_jobs do
      get root_path, headers: { "User-Agent" => safari }
      VCR.use_cassette("github/simulator") do
        with_config(simulator_build: nil) { get "/briefing/simulator_build", headers: { "User-Agent" => safari } }
      end
      post "/hoy/events", params: { events: [ { name: "$view", properties: { page: "/" }, time: Time.current.to_f } ] }.to_json,
                          headers: { "User-Agent" => safari, "Content-Type" => "application/json",
                                     "Ahoy-Visit" => cookies[:ahoy_visit], "Ahoy-Visitor" => cookies[:ahoy_visitor] }
    end

    assert_not Ahoy::Event.exists?(name: "simulator_builds#show")
    assert Analytics::Visit.sole.section_public?
  ensure
    Ahoy.api_only = true
  end
end
