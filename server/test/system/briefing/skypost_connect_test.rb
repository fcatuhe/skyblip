require "application_system_test_case"

class Briefing::SkypostConnectTest < ApplicationSystemTestCase
  SKYPOST_STORED = {
    station_name: "LFBD-MAST",
    wifi_ssid: "Clubhouse",
    relay_mode: "normal",
    feed_source: "ogn"
  }.freeze

  SKYPOST_REFUSES = {
    browser_challenge: "unknown_command",
    protocols: "unknown_command",
    diagnostics: "unknown_command"
  }.freeze

  test "connecting an activated skyPost over Bluetooth from /briefing hands off straight to its station page without adding a Go" do
    Unit.create!(device_id: "000048ca435c0a44", product: "skypost", variant: "deck", serial: 0x0020, activated_at: Time.current)
    in_chrome_on "Linux"
    in_range a_skypost
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"

      assert_current_path "/briefing/skypost/stations/post-000020"
      assert_selector "h1", text: "skyPost Deck 000020"
      assert_selector "[data-skypost-station-target='linkState']", text: /Connected over Bluetooth/
      assert_field "Station name", with: "LFBD-MAST"
      assert_field "Wi-Fi network (SSID)", with: "Clubhouse"
      screen "01-station-ble-connected"

      visit "/briefing"
      assert_no_selector ".fleet-unit"
      assert_equal [], JSON.parse(page.evaluate_script("localStorage.getItem('skyblip.devices.v1') || '[]'"))
    end
  end

  test "connecting an activated skyPost over USB from /briefing hands off straight to its station page without adding a Go" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_skypost(usbLink: true)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"

      assert_current_path "/briefing/skypost/stations/post-000020"
      assert_selector "[data-skypost-station-target='linkState']", text: /Connected over USB/
      assert_field "Station name", with: "LFBD-MAST"

      visit "/briefing"
      assert_no_selector ".fleet-unit"
      assert_equal [], JSON.parse(page.evaluate_script("localStorage.getItem('skyblip.devices.v1') || '[]'"))
    end
  end

  test "connecting a skyPost from /briefing/skypost opens its station page and connects over Bluetooth" do
    in_chrome_on "Linux"
    in_range a_skypost
    on_the_shelf do
      visit "/briefing/skypost"
      assert_button "Connect over Bluetooth"
      assert_button "Connect over USB"
      screen "02-skypost-index"

      click_button "Connect over Bluetooth"

      assert_current_path "/briefing/skypost/stations/post-000020"
      assert_selector "[data-skypost-station-target='linkState']", text: /Connected over Bluetooth/
      assert_field "Station name", with: "LFBD-MAST"
    end
  end

  test "connecting an unactivated skyPost over Bluetooth from /briefing opens /briefing/skypost/install ready to activate" do
    in_chrome_on "Linux"
    in_range a_skypost(name: "activate 0A44 skyPost", address: nil)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"

      assert_current_path "/briefing/skypost/install"
      assert_button "Activate station"
      assert_button "Disconnect"
    end
  end

  test "revisiting a cached station page from /briefing does not let the Turbo preview consume the handoff" do
    Unit.create!(device_id: "000048ca435c0a44", product: "skypost", variant: "deck", serial: 0x0020, activated_at: Time.current)
    in_chrome_on "Linux"
    in_range a_skypost
    on_the_shelf do
      visit "/briefing/skypost/stations/post-000020"
      assert_selector "h1", text: "skyPost Deck 000020"
      assert_button "Connect over Bluetooth"

      find("header.app-bar details.app-menu summary").click
      click_link "Briefing"
      assert_current_path "/briefing"

      click_button "Connect a device"
      assert_current_path "/briefing/skypost/stations/post-000020"
      assert_selector "[data-skypost-station-target='linkState']", text: /Connected over Bluetooth/
      assert_field "Station name", with: "LFBD-MAST"
    end
  end

  test "picking a skyPost over USB when pairing a Bravo shows wrong_device instead of usb_unreachable" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_go(usbLink: true), a_skypost(usbLink: true)
    on_the_shelf do
      visit "/briefing"
      page.execute_script("fakeUsb.pick = 'skyBlip Go 00012A'")
      click_button "Connect a device"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-facts", text: "Connected · USB"

      page.execute_script("fakeUsb.pick = 'skyPost Deck 000020'")
      click_button "Connect a Bravo"
      assert_selector "[data-tango-target='message']", text: "Connected skyPost Deck 000020 instead of Bravo. Connect Bravo again."
    end
  end

  private
    def a_skypost(**options)
      {
        name: "skyPost Deck 000020",
        product: "skypost",
        variant: "deck",
        address: 0x000020,
        bluetoothTag: 0x0a44,
        running: "0.8.5+3950",
        imu: "none",
        stored: SKYPOST_STORED,
        refuses: SKYPOST_REFUSES,
        **options
      }
    end
end
