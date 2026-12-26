require "application_system_test_case"

class Briefing::BluetoothCheckTest < ApplicationSystemTestCase
  test "Chrome on Linux without Web Serial lists the flag to turn on and offers no connection until it is on" do
    in_chrome_on "Linux"
    without_web_serial
    visit "/briefing"
    within ".bluetooth-check" do
      assert_selector "h2", text: "Switch on Bluetooth in this browser"
      assert_selector "[data-check=flag]", text: "Turn on Web Bluetooth To do"
      assert_button text: %r{\Achrome://flags/#enable-web-bluetooth\s+Copy\z}
      assert_selector "[data-check=adapter]", text: "Turn on Bluetooth Checked once Web Bluetooth is on"
      assert_text "sudo systemctl enable --now bluetooth"
      assert_selector "[data-check=remember]", text: "Reconnect your devices by themselves Checked once Web Bluetooth is on"
    end
    assert_no_selector ".fleet-unsupported"
    assert_no_button "Connect a device"
    screen "20-bluetooth-flag"
  end

  test "Chrome on Linux with Web Serial collapses the Bluetooth checklist and offers Connect directly" do
    in_chrome_on "Linux"
    without_web_bluetooth
    visit "/briefing"
    assert_selector ".bluetooth-check.is-collapsed details:not([open])"
    assert_text "Want to connect over Bluetooth instead?"
    assert_no_selector ".fleet-unsupported"
    assert_button "Connect a device"
    assert_no_button "Connect with a USB cable"
    assert_link "Add a device"

    find(".bluetooth-check-summary").click
    assert_selector ".bluetooth-check details[open]"
    assert_selector "[data-check=flag]", text: "Turn on Web Bluetooth To do"
  end

  test "an adapter that comes back clears the list, and the device connects and installs" do
    in_chrome_on "Linux"
    without_web_serial
    in_range a_go, adapter: false
    on_the_shelf do
      visit "/briefing"
      within ".bluetooth-check" do
        assert_selector "[data-check=flag]", text: "Done"
        assert_selector "[data-check=adapter]", text: "Turn on Bluetooth To do"
        assert_selector "[data-check=remember]", text: "Optional"
      end
      assert_no_button "Connect a device"
      screen "21-bluetooth-adapter"

      page.execute_script("fakeFleet.plugAdapter(true)")
      assert_no_selector ".bluetooth-check"
      click_button "Connect a device"
      assert_current_path "/briefing/devices/go-00012a"
      assert_selector ".unit-banner", text: "0.1.0+1765 is out."
    end
  end

  test "Chrome on macOS shows no list while its adapter is present" do
    in_chrome_on "macOS"
    in_range a_go
    visit "/briefing"
    assert_button "Connect a device"
    assert_no_selector ".bluetooth-check"
  end

  test "a device page holds its connect button while Windows has no adapter" do
    in_chrome_on "Windows"
    without_web_serial
    in_range a_go, adapter: false
    on_the_shelf do
      visit "/briefing/devices/go-00012a"
      within(".bluetooth-check") { assert_selector "[data-check=adapter]", text: "To do" }
      assert_no_selector "[data-check=flag]", visible: true
      assert_no_text "sudo systemctl"
      within(".unit") { assert_no_button "Connect" }
      screen "22-bluetooth-device-page"

      page.execute_script("fakeFleet.plugAdapter(true)")
      assert_no_selector ".bluetooth-check"
      within(".unit") { click_button "Connect" }
      assert_selector ".aircraft-row", text: "F-JXYZ"
      assert_selector ".unit-row", text: /is out|up to date/, wait: 15
    end
  end

  test "an Android browser without Web Bluetooth is sent to Chrome or Edge, not to Android or a computer" do
    page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: <<~JS)
      Object.defineProperty(navigator, 'userAgentData', { value: undefined });
      Object.defineProperty(navigator, 'userAgent', { value: 'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 (KHTML, like Gecko) Version/4.0 Chrome/159.0.0.0 Mobile Safari/537.36 [FB_IAB/FB4A;FBAV/490.0.0.0;]' });
    JS
    without_web_bluetooth
    visit "/briefing"
    screen "23-no-bluetooth-android"
    assert_selector ".fleet-unsupported h1", text: "Open this in Chrome or Edge"
    assert_no_text "Open this on Android or a computer"
    assert_button "Copy the link"
    assert_no_button "Connect a device"
  end

  test "Chrome that works but forgets its devices offers the reconnection flag as a tip, and never holds Connect or Setup back" do
    %w[macOS Windows Android Linux].each do |platform|
      in_chrome_on platform, mobile: platform == "Android"
      in_range a_go
      with_installers do
        visit "/briefing"
        within ".reconnect-tip" do
          assert_text "Reconnect your devices by themselves"
          assert_text "Bluetooth works in this browser. This step is optional."
          assert_button text: %r{\Achrome://flags/#enable-web-bluetooth-new-permissions-backend\s+Copy\z}
        end
        assert_no_text "Switch on Bluetooth in this browser"
        assert_no_selector ".bluetooth-check"
        assert_button "Connect a device"
        assert_link "Add a device"
        screen "24-reconnect-tip" if platform == "macOS"

        visit "/briefing/setup"
        assert_button "It is switched on nearby"
      end
    end
  end

  test "a hidden tip stays hidden after a reload, and Settings still shows it" do
    in_chrome_on "macOS"
    in_range a_go
    visit "/briefing"
    click_button "Hide this tip"
    assert_no_selector ".reconnect-tip"

    visit "/briefing"
    assert_button "Connect a device"
    assert_no_selector ".reconnect-tip"

    visit "/briefing/preferences"
    assert_selector ".reconnect-tip", text: "chrome://flags/#enable-web-bluetooth-new-permissions-backend"
    assert_no_button "Hide this tip"
  end

  test "Chrome that remembers its devices shows no tip" do
    in_chrome_on "macOS"
    in_range a_go
    page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source: "fakeFleet.remembersGrants()")
    %w[/briefing /briefing/preferences].each do |path|
      visit path
      assert_no_selector ".reconnect-tip"
    end
  end

  test "Firefox never shows the tip, and blocked Bluetooth keeps the flag inside its list" do
    in_firefox
    in_range a_go
    visit "/briefing/preferences"
    assert_no_selector ".reconnect-tip"

    in_chrome_on "Windows"
    in_range a_go, adapter: false
    visit "/briefing"
    within(".bluetooth-check") { assert_selector "[data-check=remember]", text: "Optional" }
    assert_no_selector ".reconnect-tip"
  end
end
