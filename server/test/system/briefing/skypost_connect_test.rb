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

  test "connecting an unassigned skyPost on another station's named page blocks writes and offers Setup for the unassigned station" do
    in_chrome_on "Linux"
    in_range a_skypost(name: "activate 0A44 skyPost", address: nil)
    VCR.use_cassette("github/unavailable", allow_playback_repeats: true) do
      visit "/briefing/skypost/stations/post-00012a"
      click_button "Connect over Bluetooth"

      assert_selector "[data-skypost-station-target='notice']", text: "Connected to an unassigned skyPost station, not post-00012a."
      assert_selector "form.unit-settings fieldset[disabled]"
      assert_button "Apply to station", disabled: true
      assert_no_button "Activate station"
      assert_no_button "Update firmware (.bin)"
      screen "03-unassigned-station-blocked"

      click_button "Set up this station"
      assert_current_path "/briefing/skypost/install"
      assert_button "Activate station"
    end
  end

  test "installing a local factory image validates before erasing, opens review, resets the file input, and shows Linux dialout help" do
    in_chrome_on "Linux"
    in_range
    plugged_in({ product: "skypost", mode: "esp_rom" })
    VCR.use_cassette("github/unavailable", allow_playback_repeats: true) do
      visit "/briefing/skypost/install"
      assert_selector "section[aria-labelledby='skypost-install-linux'] code", text: "sudo usermod -aG dialout $USER"
      assert_selector "section[aria-labelledby='skypost-install-linux'] code", text: "sudo usermod -aG uucp $USER"
      assert_no_text "dialout_note"

      Dir.mktmpdir do |dir|
        bad_path = File.join(dir, "bad.bin")
        File.binwrite(bad_path, "\xE9" + ("\x00" * 127))
        find("input[type='file'][accept='.bin']").attach_file(bad_path)
        assert_selector "[data-skypost-install-target='status']", text: "Select a valid skyPost .factory.bin or retry the download."
        assert_equal "", find("input[type='file'][accept='.bin']").value
        assert_selector "[data-skypost-install-target='review']", visible: :hidden

        good_path = File.join(dir, "skypost-0.9.0.factory.bin")
        File.binwrite(good_path, valid_skypost_factory_bin)
        find("input[type='file'][accept='.bin']").attach_file(good_path)
        assert_selector "[data-skypost-install-target='review']", visible: true, text: /Ready to flash skypost-0\.9\.0\.factory\.bin \(0\.9\.0\+4000\)/
        assert_button "Confirm and flash"
        assert_button "Cancel"
        assert_equal "", find("input[type='file'][accept='.bin']").value
        assert_equal [], page.evaluate_script("fakeUsb.asked")
        screen "04-skypost-install-local-review"

        click_button "Cancel"
        assert_selector "[data-skypost-install-target='review']", visible: :hidden
      end
    end
  end

  private
    def valid_skypost_factory_bin
      total = 0x320000
      slot_start = 0x20000
      bytes = ("\xFF".b * total)
      bytes.setbyte(0, 0xE9)
      bytes[12, 2] = [ 9 ].pack("v")

      class_uuid = [ "0545ac4c7bfa5292a1b3e0690ec49dda" ].pack("H*")
      prot_entry = [ 0x0075, class_uuid.bytesize ].pack("vv") + class_uuid
      prot_area = [ 0x6908, 4 + prot_entry.bytesize ].pack("vv") + prot_entry
      key_entry = [ 0x0001, 32 ].pack("vv") + ("\xB2".b * 32)
      tlv_area = [ 0x6907, 4 + key_entry.bytesize ].pack("vv") + key_entry
      payload = ("\xAA".b * 1024)
      header = [ 0x96F3B83D, 0, 32, prot_area.bytesize, payload.bytesize, 0, 0, 9, 0, 4000, 0 ].pack("VVvvVVCCvVV")
      app = header + payload + prot_area + tlv_area
      bytes[slot_start, app.bytesize] = app
      bytes.setbyte(total - 24, 0x01)
      bytes[total - 16, 16] = [ "77c295f360d2ef7f3552500f2cb67980" ].pack("H*")
      bytes
    end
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
