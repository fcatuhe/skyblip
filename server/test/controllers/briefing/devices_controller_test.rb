require "test_helper"

class Briefing::DevicesControllerTest < ActionDispatch::IntegrationTest
  test "the app opens on the devices this browser knows, and links its manifest" do
    get briefing_root_path

    assert_response :success
    assert_select "nav.fleet--home[data-controller=fleet]"
    assert_select "button[aria-label=?]", "Connect a device"
    assert_select "link[rel=manifest][href='/briefing/manifest']"
    assert_select ".site-footer", count: 0
  end

  test "a device page names the device from its address, before any link" do
    get briefing_device_path(slug: "go-00012a")

    assert_response :success
    assert_select "h1", text: "skyBlip Go 00012A"
    assert_select "nav.fleet--rail[data-fleet-current-value=go-00012a]"
    assert_select "a[href='/briefing/devices/go-00012a/firmware']", minimum: 1
    assert_select "main script, main style, main [style], main [onclick]", count: 0
  end

  test "a Bravo page names the Bravo, in French too, at the same address" do
    cookies[:locale] = "fr"
    get briefing_device_path(slug: "bravo-3f2a")

    assert_response :success
    assert_select "html[lang=fr]"
    assert_select "h1", text: "skyBlip Bravo 3F2A"
    assert_select "link[rel=manifest][href='/briefing/manifest']"
  end

  test "the screen setting offers every unit the standard drive or a constantly powered screen" do
    get briefing_device_path(slug: "go-000001")

    assert_select "form.unit-settings [data-channels]", count: 0
    assert_equal [ "Standard", "Constantly powered" ], css_select("select[name=panel_drive] option").map(&:text)
    assert_select "#unit-panel-drive-hint", text: "Choose Constantly powered if the picture fades or blinks after each update."
  end

  test "disconnecting sits beside the device's name, and the menu keeps only forgetting" do
    get briefing_device_path(slug: "go-000001")

    assert_select ".unit-head > button.unit-disconnect[hidden][data-action='unit#unlink']", text: "Disconnect"
    assert_select ".unit-menu button", count: 1
    assert_select ".unit-menu button[data-action='unit#askToForget']"
  end

  test "a Go and a Bravo both offer the switch to cable mode" do
    %w[go-00012a bravo-3f2a].each do |slug|
      get briefing_device_path(slug:)
      assert_select "select[name=power_switch] option", count: 2
      assert_select "select[name=power_switch] option[value=cable]", text: "Cable, with the master switch"
    end
  end

  test "a device page holds the aircraft, then the settings with their setup group, then the device rows" do
    get briefing_device_path(slug: "go-00012a")

    sections = css_select(".unit > section").map { it["class"] }
    assert_equal %w[aircraft unit-settings-section unit-device], sections.last(3)
    assert_select ".aircraft form.aircraft-editor select[name=aircraft_type]"
    assert_select ".aircraft form.aircraft-editor input[name=flarm_id]"
    assert_select "#aircraft-callsign[aria-describedby=aircraft-callsign-hint]"
    assert_select "#aircraft-callsign-hint", text: /the name they hear on the radio/
    assert_select "form.unit-settings [name=aircraft_type], form.unit-settings [name=callsign]", count: 0
    assert_select "form.unit-settings [name=range]", count: 0
    assert_equal %w[alarm units plot mode_s power_switch panel_drive], css_select("form.unit-settings [name]").map { it["name"] }
    assert_select "form.unit-settings select[name=plot] option[value=to_scale]", text: "To scale"
    assert_select ".unit-settings-section > .tango"
    assert_equal %w[firmware diagnostics browsers], css_select(".unit-device a.unit-row").map { it["href"].split("/").last }
  end

  test "each device explains its own ICAO address in its own terms" do
    get briefing_device_path(slug: "go-00012a")
    assert_select "#aircraft-address-hint", text: /The Go transmits under it/

    get briefing_device_path(slug: "bravo-3f2a")
    assert_select "#aircraft-address-hint", text: /Bravo leaves it out of the traffic/
  end

  test "an address that names no skyBlip is not a device page" do
    get "/briefing/devices/softrf-1a2b3c"

    assert_response :not_found
  end
end
