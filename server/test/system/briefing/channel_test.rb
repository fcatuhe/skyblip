require "application_system_test_case"

class Briefing::ChannelTest < ApplicationSystemTestCase
  RELEASE = "88A4BEF5".freeze
  DEVELOPMENT = "212602F2".freeze

  test "a release unit on the production bootloader that chooses development is sent to the cable, and the unit keeps the choice" do
    in_range a_go(running: "0.1.0+1765", key: RELEASE, downgrade: false, bootloaderKeys: [ RELEASE ], channel: { held: nil, at: 0 })
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_button "Disconnect", wait: 15
      screen "60-device-disconnect-beside-name"

      click_link "Firmware"
      find(".unit-row", text: "Channel").click
      assert_current_path "/briefing/devices/go-00012a/firmware/channel"
      assert_selector ".channel-runs", text: "Runs v0.1.0, production bootloader."
      assert_checked_field "Release"
      assert_no_selector ".channel-beta"
      screen "61-channel-release"

      choose "Development"
      assert_selector ".channel-said", text: "Development builds need the development bootloader, installed once by USB cable."
      assert_link "Install by USB cable", href: "/briefing/setup?channel=development"
      assert_no_link "Go to Firmware"
      assert_equal({ "held" => "development", "at" => page.evaluate_script("#{unit("00012A")}.channel.at") }, page.evaluate_script("#{unit("00012A")}.channel"))
      screen "62-channel-development-needs-cable"

      click_link "Back to firmware"
      assert_selector ".firmware-status", text: "Development builds need one install by USB cable first"
      assert_selector ".unit-row", text: /Channel\s+Development/
    end
  end

  test "a development unit follows development, shows the beta settings and the way back to the production bootloader" do
    in_range a_go(running: "0.1.0+1765", bootloaderKeys: [ DEVELOPMENT, RELEASE ], channel: { held: nil, at: 0 }, stored: { aircraft_type: 3, units: "nautical", callsign: "F-JXYZ", aircraft_address: 0, alarm: "soft", flarm_id: 0, power_switch: "button", panel_drive: "standard" })
    on_the_shelf do
      connect_device
      click_link "Firmware"
      find(".unit-row", text: "Channel").click
      assert_selector ".channel-runs", text: "Runs 0.1.0+1765, development, development bootloader."
      assert_checked_field "Development"
      assert_selector ".channel-said", text: "Up to date on Development."
      assert_select "Screen refresh", selected: "Standard"
      assert_selector ".channel p.note", text: "To return to the production bootloader, install Release by USB cable."
      screen "63-channel-development"
    end
  end
end
