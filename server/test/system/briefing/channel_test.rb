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
      assert_selector ".channel-runs", text: "Runs v0.1.0"
      assert_selector ".channel-runs .chip:not(.is-off-release)", text: "Release"
      assert_selector ".channel-runs .chip:not(.is-off-release)", text: "Production bootloader"
      assert_checked_field "Release"
      screen "61-channel-release"

      choose "Development"
      assert_selector ".channel-said", text: "Development builds need the development bootloader, which goes on once by USB cable. The USB install guides you step by step"
      assert_link "Install by USB cable", href: "/briefing/setup?channel=development"
      assert_no_link "Go to Firmware"
      assert_equal({ "held" => "development", "at" => page.evaluate_script("#{unit("00012A")}.channel.at") }, page.evaluate_script("#{unit("00012A")}.channel"))
      screen "62-channel-development-needs-cable"

      click_link "Back to firmware"
      assert_selector ".firmware-status", text: "The USB install guides you step by step"
      assert_link "Install by USB cable", href: "/briefing/setup?channel=development"
      assert_selector ".unit-row .chip.is-off-release", text: "Development"
    end
  end

  test "a link that proposes beta checks it once the device connects, and the unit switches only when the pilot says so" do
    in_range a_go(running: "0.1.0+1765", key: RELEASE, downgrade: false, bootloaderKeys: [ RELEASE ], channel: { held: nil, at: 0 })
    on_the_shelf do
      visit "/briefing/devices/go-00012a/firmware/channel?channel=beta"
      within(".unit") { click_button "Connect" }
      assert_checked_field "Beta", wait: 15
      assert_no_selector ".channel-said", text: "Up to date"
      assert_nil page.evaluate_script("#{unit("00012A")}.channel.held")
      screen "66b-channel-proposed-by-link"

      click_button "Switch to Beta"
      assert_no_button "Switch to Beta"
      assert_selector ".channel-said", text: /Beta|published/
      assert_checked_field "Beta"
      assert_equal "beta", page.evaluate_script("#{unit("00012A")}.channel.held")
      assert_current_path "/briefing/devices/go-00012a/firmware/channel"
    end
  end

  test "a link that proposes a channel Briefing does not offer switches nothing" do
    in_range a_go(running: "0.1.0+1765", key: RELEASE, downgrade: false, bootloaderKeys: [ RELEASE ], channel: { held: nil, at: 0 })
    on_the_shelf do
      visit "/briefing/devices/go-00012a/firmware/channel?channel=nightly"
      within(".unit") { click_button "Connect" }
      assert_checked_field "Release", wait: 15
      assert_no_button "Switch to", exact: false
    end
  end

  test "the firmware page says it loads the published list, and shows the Channel row once it has" do
    in_range a_go(running: "0.1.0+1765", key: RELEASE, downgrade: false, bootloaderKeys: [ RELEASE ], channel: { held: nil, at: 0 })
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_button "Disconnect", wait: 15
      page.execute_script(<<~JS)
        addEventListener("turbo:before-fetch-request", event => {
          if (!event.detail.url.pathname.startsWith("/briefing/firmwares")) return
          event.preventDefault()
          window.releaseShelf = event.detail.resume
        })
      JS
      click_link "Firmware"
      page.document.synchronize { page.evaluate_script("Boolean(window.releaseShelf)") || raise(Capybara::ExpectationNotMet, "the published list was not asked for") }
      assert_selector ".firmware-status", text: "Loading the published firmware."
      assert_no_selector ".unit-row", text: "Channel"

      page.execute_script("releaseShelf()")
      assert_selector ".unit-row", text: "Channel"
      assert_selector ".firmware-status", text: /\S/
    end
  end

  test "a development build picked on the production bootloader is not fetched, and the page leads to the USB install" do
    in_range a_go(running: "0.1.0+1765", key: RELEASE, downgrade: false, bootloaderKeys: [ RELEASE ], channel: { held: nil, at: 0 })
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_button "Disconnect", wait: 15
      click_link "Firmware"
      find(".firmware-other summary").click
      select "skyBlip dev 0.1.0+1765 · USB install first", from: "firmware-shelf"
      assert_selector ".firmware-status", text: "Development builds need the development bootloader, which goes on once by USB cable."
      assert_link "Install by USB cable", href: "/briefing/setup?channel=development"
      assert_no_button "Install", exact: true
      assert_no_button "Install 0.1.0+1765"
      screen "65-firmware-development-needs-cable"
    end
  end

  test "a development unit follows development, with the way back to the production bootloader" do
    in_range a_go(running: "0.1.0+1765", bootloaderKeys: [ DEVELOPMENT, RELEASE ], channel: { held: nil, at: 0 })
    on_the_shelf do
      connect_device
      click_link "Firmware"
      find(".unit-row", text: "Channel").click
      assert_selector ".channel-runs", text: "Runs 0.1.0+1765"
      assert_selector ".channel-runs .chip.is-off-release", text: "Development bootloader"
      assert_checked_field "Development"
      assert_selector ".channel-said", text: "Up to date on Development."
      assert_selector ".channel p.note", text: "To return to the production bootloader, install Release by USB cable."
      screen "63-channel-development"
    end
  end
end
