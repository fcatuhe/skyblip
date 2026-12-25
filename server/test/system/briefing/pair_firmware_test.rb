require "application_system_test_case"

class Briefing::PairFirmwareTest < ApplicationSystemTestCase
  test "Update Go and Bravo from Go's banner connects an offline Bravo and uploads both in parallel with serialized button presses" do
    in_range paired_go(uploadPauseMs: 500, rebootMs: 250, probationMs: 250),
      paired_bravo(uploadPauseMs: 500, rebootMs: 250, probationMs: 250)
    on_the_shelf do
      connect_device
      within(".unit-banner") do
        assert_button "Update Go and Bravo"
        assert_no_link "Update"
      end
      screen "02-device-banner"
      within(".unit-banner") { click_button "Update Go and Bravo" }

      assert_current_path "/briefing/devices/go-00012a/firmware"
      assert_glass "FIRMWARE"
      assert_selector ".firmware-partner-name", text: "Bravo 5C1D"
      assert_selector ".firmware-partner .firmware-status", text: "Its update is next."
      screen "04-confirm-go"

      page.execute_script("#{unit("Go 00012A")}.press()")
      assert_selector ".firmware-unit-name", text: "Go 00012A"
      assert_selector ".firmware .firmware-status", text: "Sending 0.1.0+1765"
      assert_selector ".glass-lamp", text: "The LED above the button blinks green fast."
      assert_selector ".firmware-partner .firmware-status", text: "Press its button to start."
      screen "05-confirm-bravo"

      page.execute_script("#{unit("Bravo 5C1D")}.press()")
      assert_selector ".firmware .firmware-status", text: "Sending 0.1.0+1765"
      assert_selector ".firmware-partner .firmware-status", text: "Sending 0.1.0+1765"
      within(".fleet--rail") { assert_no_selector ".fleet-unit-news", text: "0.1.0+1765 is out" }
      screen "06-parallel-upload"

      assert_selector ".firmware .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_selector ".firmware-partner .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_link "Back to settings"
      screen "07-both-done"
    end
  end

  test "Update Go and Bravo from the home list with both offline starts Go immediately, then connects Bravo in one click for parallel upload" do
    in_range paired_go(uploadPauseMs: 500, rebootMs: 200, probationMs: 200),
      paired_bravo(uploadPauseMs: 500, rebootMs: 200, probationMs: 200)
    on_the_shelf do
      remember_pair
      visit "/briefing"
      assert_selector ".fleet-unit.has-partners", text: "Go 00012A"
      screen "01-home-pair"

      click_button "Update Go and Bravo"
      assert_current_path "/briefing/devices/go-00012a/firmware"
      assert_glass "FIRMWARE"
      assert_selector ".firmware-partner .firmware-status", text: "Its update starts once it connects."

      page.execute_script("#{unit("Go 00012A")}.press()")
      assert_selector ".firmware .firmware-status", text: "Sending 0.1.0+1765"
      screen "08-connect-bravo-while-go-uploads"

      within(".firmware-partner") { click_button "Connect Bravo 5C1D" }
      assert_selector ".glass-lamp", text: "The LED above the button blinks green fast."

      page.execute_script("#{unit("Bravo 5C1D")}.press()")
      assert_selector ".firmware-partner .firmware-status", text: "Sending 0.1.0+1765"

      assert_selector ".firmware .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_selector ".firmware-partner .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
    end
  end

  test "two trusted paired units update in parallel in one click with no button presses" do
    in_range paired_go(uploadPauseMs: 500, rebootMs: 200, probationMs: 200),
      paired_bravo(uploadPauseMs: 500, rebootMs: 200, probationMs: 200)
    on_the_shelf do
      remember_pair
      trust_both
      find(".fleet-unit-link", text: "Go 00012A").click
      assert_on_unit "Go 00012A"
      click_link "Firmware"
      assert_button "Update Go and Bravo"
      assert_button "Go only"
      screen "03-firmware-ready"

      click_button "Update Go and Bravo"
      assert_selector ".firmware .firmware-status", text: "Sending 0.1.0+1765"
      assert_selector ".firmware-partner .firmware-status", text: "Sending 0.1.0+1765"
      assert_no_selector ".glass-prompt"

      assert_selector ".firmware .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_selector ".firmware-partner .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
    end
  end

  test "Update Go and Bravo still starts both uploads when the Firmware page is already in Turbo's cache" do
    in_range paired_go(uploadPauseMs: 500, rebootMs: 200, probationMs: 200),
      paired_bravo(uploadPauseMs: 500, rebootMs: 200, probationMs: 200)
    on_the_shelf do
      remember_pair
      trust_both
      find(".fleet-unit-link", text: "Go 00012A").click
      assert_on_unit "Go 00012A"
      click_link "Firmware"
      assert_button "Update Go and Bravo"

      click_link "Back to skyBlip Go 00012A"
      assert_on_unit "Go 00012A"
      within(".unit-banner") { click_button "Update Go and Bravo" }

      assert_current_path "/briefing/devices/go-00012a/firmware"
      assert_selector ".firmware .firmware-status", text: "Sending 0.1.0+1765"
      assert_selector ".firmware-partner .firmware-status", text: "Sending 0.1.0+1765"
      assert_selector ".firmware .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_selector ".firmware-partner .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
    end
  end

  test "when Go is already up to date, connecting its paired Bravo on Firmware updates only Bravo" do
    in_range paired_go(running: "0.1.0+1765"), paired_bravo(rebootMs: 200, probationMs: 200)
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_selector ".firmware .firmware-status", text: "Your device is running the latest image, 0.1.0+1765."
      assert_no_button "Update Go and Bravo"
      screen "09-go-current-bravo-update"

      within(".firmware-partner") { click_button "Connect Bravo 5C1D" }
      assert_selector ".glass-lamp", text: "The LED above the button blinks green fast."
      page.execute_script("#{unit("Bravo 5C1D")}.press()")

      assert_selector ".firmware-partner .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_selector ".firmware .firmware-status", text: "Your device is running the latest image, 0.1.0+1765."
    end
  end

  test "a partner that drops Bluetooth mid-upload shows reconnect while Go finishes, and reconnecting resumes Bravo's upload" do
    in_range paired_go(uploadPauseMs: 500, rebootMs: 200, probationMs: 200),
      paired_bravo(uploadDelayMs: 200, rebootMs: 200, probationMs: 200)
    on_the_shelf do
      connect_device
      within(".unit-banner") { click_button "Update Go and Bravo" }
      assert_glass "FIRMWARE"
      page.execute_script("#{unit("Go 00012A")}.press()")
      assert_selector ".glass-lamp", text: "The LED above the button blinks green fast."
      page.execute_script("#{unit("Bravo 5C1D")}.press()")
      assert_selector ".firmware-partner .firmware-status", text: "Sending 0.1.0+1765"

      page.execute_script("#{unit("Bravo 5C1D")}.drop()")
      assert_selector ".firmware-partner .unit-message", text: "The connection dropped during the upload."
      assert_selector ".firmware-partner button", text: "Reconnect Bravo 5C1D"

      assert_selector ".firmware .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
      assert_selector "a.button-app--quiet", text: "Back to settings"
      screen "10-partner-drop-error"

      page.execute_script("#{unit("Bravo 5C1D")}.uploadDelayMs = 0")
      within(".firmware-partner") { click_button "Reconnect Bravo 5C1D" }
      assert_selector ".firmware-partner .firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 30
    end
  end

  private
    def paired_go(**options) = a_go(bluetoothTag: 0x1b2c, pairedTag: 0x5c1d, mtu: 498, **options)
    def paired_bravo(**options) = a_bravo(name: "skyBlip Bravo 5C1D", bluetoothTag: 0x5c1d, pairedTag: 0x1b2c, mtu: 498, **options)

    def remember_pair
      connect_device
      page.execute_script("fakeFleet.pick = 'Bravo 5C1D'")
      find(".fleet-connect-new").click
      assert_on_unit "Bravo 5C1D"
    end

    def trust_both
      select "Cable, with the master switch", from: "Power"
      click_button "Apply 1 change"
      page.execute_script("#{unit("Bravo 5C1D")}.press()")
      assert_selector ".unit-message.is-good", text: "Applied on the device."

      find(".fleet-unit-link", text: "Go 00012A").click
      assert_on_unit "Go 00012A"
      select "km, km/h", from: "Units"
      click_button "Apply 1 change"
      page.execute_script("#{unit("Go 00012A")}.press()")
      assert_selector ".unit-message.is-good", text: "Applied on the device."
    end

    def assert_on_unit(name)
      assert_selector ".fleet-unit-link[aria-current=page]", text: name
      assert_no_selector "html[aria-busy]", visible: :all
      assert_selector ".unit-row", text: /is out|up to date|needs its firmware/, wait: 15
    end
end
