require "application_system_test_case"

class Briefing::FirmwareTest < ApplicationSystemTestCase
  test "a device behind the newest image of its track is offered it, and comes back on it by itself" do
    in_range a_go(mtu: 498, holds: %w[upload reboot probation])
    on_the_shelf do
      connect_device
      within(".unit-banner") { click_link "Update" }
      assert_current_path "/briefing/devices/go-00012a/firmware"
      assert_button "Install 0.1.0+1765"
      screen "20-firmware-ready"

      click_button "Install 0.1.0+1765"
      assert_glass "FIRMWARE"
      screen "21-firmware-asking"

      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"
      assert_no_selector ".firmware-other"
      assert_no_selector ".unit-menu"
      assert_selector ".firmware-progress-text", text: /\d+ %, \d+ of 392 kB/
      screen "22-firmware-uploading"

      release "00012A", "upload"
      assert_selector ".firmware-status", text: "The device is installing the firmware and restarting. This takes about thirty seconds. It connects again by itself.", wait: 30
      screen "23-firmware-restarting"

      release "00012A", "reboot"
      assert_selector ".firmware-status", text: "0.1.0+1765 is starting.", wait: 10
      screen "24-firmware-probation"

      release "00012A", "probation"
      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 10
      assert_selector ".fleet-unit.is-linked", text: "Go 00012A"
      screen "25-firmware-done"

      click_link "Back to settings"
      assert_no_selector ".unit-banner"
      assert_selector ".unit-row", text: "0.1.0+1765, development · up to date"
    end
  end

  test "a device that just installed one image installs another without a reload" do
    in_range a_go(mtu: 498)
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 40

      find(".firmware-other summary").click
      select "0.1.0+1765, with the motion sensor firmware", from: "firmware-shelf"
      screen "25a-firmware-another-image"
      assert_no_selector ".firmware-status.is-good"
      assert_no_link "Back to settings"
      page.execute_script("#{unit("00012A")}.holds = [ 'upload' ]")
      click_button "Install 0.1.0+1765"
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"
      release "00012A", "upload"
      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 40
      assert_link "Back to settings"
    end
  end

  test "a device on a release is named by the release's tag alone, not by its build or its track" do
    in_range a_go(running: "0.1.0+1765", key: "88A4BEF5", downgrade: false)
    on_the_shelf do
      visit "/briefing"
      click_button "Connect a device"
      assert_selector ".unit-facts", exact_text: "Connected · Bluetooth · 82 % · On the ground · v0.1.0", wait: 15
      assert_selector ".unit-row", text: /\AFirmware\s+v0\.1\.0\z/
      assert_no_selector ".unit-row", text: "0.1.0+1765"
      screen "28-release-named-by-tag"
    end
  end

  test "a Go+ whose motion sensor holds another firmware is offered the full image, and holds the new one after" do
    in_range a_go(running: "0.1.0+1748", imu: "0123456789abcdef", mtu: 498)
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765, with the motion sensor firmware"
      page.execute_script("#{unit("00012A")}.press()")

      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 40
      assert_not_equal "0123456789abcdef", page.evaluate_script("#{unit("00012A")}.imu")
    end
  end

  test "a Go+ on the newest version whose motion sensor has no firmware is told so, and the full image of that version restores it" do
    in_range a_go(running: "0.1.0+1765", imu: "missing", mtu: 498)
    on_the_shelf do
      connect_device
      assert_selector ".unit-banner", text: "The motion sensor has no firmware, so the slip ball is off. Your device is running 0.1.0+1765."
      assert_selector ".unit-row", text: "0.1.0+1765, development · the motion sensor needs its firmware"
      screen "27a-motion-sensor-without-firmware"

      within(".unit-banner") { click_link "Update" }
      assert_selector ".firmware-status", text: "The motion sensor has no firmware, so the slip ball is off. Install 0.1.0+1765 again, with the motion sensor firmware."
      screen "27b-motion-sensor-firmware-offered"
      click_button "Install 0.1.0+1765, with the motion sensor firmware"
      page.execute_script("#{unit("00012A")}.press()")

      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 40
      click_link "Back to settings"
      assert_no_selector ".unit-banner"
      assert_selector ".unit-row", text: "0.1.0+1765, development · up to date"
    end
  end

  test "a device behind is told what changed in every build since its own, up to the one offered" do
    in_range a_go(running: "0.1.0+1748")
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_button "Install 0.1.0+1765"
      within(".firmware-changes") do
        assert_equal %w[0.1.0+1765 0.1.0+1758], all("h3").map(&:text)
        assert_link "infra(deps): track emsdk, doctest and Zephyr with Dependabot", href: "https://github.com/fcatuhe/skyblip/pull/351"
        assert_no_text "count every question down"
      end
      screen "20a-firmware-changes"
    end
  end

  test "an install that comes back on the old firmware says so, and the report reaches skyBlip by itself" do
    in_range a_go(mtu: 498, holds: %w[upload reboot], failure: { image: "confirmed" })
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"
      assert_no_selector ".firmware-report"
      release "00012A", "upload"
      assert_selector ".firmware-status", text: "The device is installing the firmware and restarting", wait: 30
      release "00012A", "reboot"
      assert_selector ".unit-message", text: "The device restarted on 0.1.0+1000 instead of 0.1.0+1765. It kept no record of the installation.", wait: 10
      assert_no_selector ".firmware-progress"
      assert_selector ".firmware-report", text: /skyBlip received the details of this failure\. .* give your support code [0-9A-Z]{4}-[0-9A-Z]{4}\./
      screen "28-firmware-no-record"

      reported = journaled("device.install_reported")
      assert_equal [ "no_record", "0.1.0+1000", "0.1.0+1765", false ], reported.payload.values_at("cause", "running", "tried", "report")
      assert_equal "go-00012a", reported.device
    end
  end

  test "an install that comes back on the old firmware says so to a pilot who left the page during the restart" do
    in_range a_go(mtu: 498, holds: %w[upload reboot], failure: { image: "confirmed" })
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"
      click_link "Back to skyBlip Go 00012A"
      release "00012A", "upload"
      assert_selector ".unit-facts", text: "Restarting", wait: 30
      release "00012A", "reboot"
      assert_selector ".unit-facts", text: "Connected", wait: 10

      click_link "Firmware"
      assert_selector ".unit-message", text: "The device restarted on 0.1.0+1000 instead of 0.1.0+1765. It kept no record of the installation."
      screen "28a-firmware-no-record-after-leaving"
    end
  end

  test "an install confirms and records device.installed even after the pilot leaves the firmware page" do
    in_range a_go(mtu: 498, holds: %w[upload reboot probation])
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"
      click_link "Back to skyBlip Go 00012A"
      assert_current_path "/briefing/devices/go-00012a"

      release "00012A", "upload"
      assert_selector ".unit-facts", text: "Restarting", wait: 30
      release "00012A", "reboot"
      assert_selector ".unit-facts", text: "Connected", wait: 10
      # Real firmware updates its image state in memory without pushing an unsolicited update frame.
      page.execute_script("#{unit("00012A")}.image = 'confirmed'")

      installed = journaled("device.installed")
      assert_equal [ "0.1.0+1000", "0.1.0+1765" ], installed.payload.values_at("from", "to")
      assert_equal "go-00012a", installed.device
      assert_no_selector ".unit-banner"
      assert_selector ".unit-row", text: "0.1.0+1765, development · up to date"
    end
  end

  test "a Bravo that reverted names how far the new firmware got, whenever the page connects" do
    report = { check: "matched", swap: "test", request_error: 0, boots: 2, probation_boots: 1, proof: "started", reset: "watchdog" }
    in_range a_bravo(image: "reverted", from: "0.1.0+40", to: "0.1.0+44", installReport: report)
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_selector ".unit-message", text: "The new firmware started but stopped before completing its checks. The device went back to its previous firmware."
      assert_selector ".firmware-report", text: "skyBlip received the details of this failure."
      screen "29-firmware-reverted-report"

      reported = journaled("device.install_reported")
      assert_equal [ "probation_failed", "reverted", "0.1.0+40", "0.1.0+44", "matched", 1, "watchdog" ],
        reported.payload.values_at("cause", "image", "from", "to", "check", "probation_boots", "reset")
    end
  end

  test "a device on the newest image is told so, and can still install a file of its own" do
    in_range a_go(running: "0.1.0+1765")
    on_the_shelf do
      connect_device
      assert_selector ".unit-row", text: "up to date"
      assert_no_selector ".unit-banner"
      click_link "Firmware"
      assert_selector ".firmware-status", text: "Your device is running the latest image, 0.1.0+1765."
      assert_no_selector ".firmware-changes"
      find(".firmware-other summary").click
      assert_field "Or a file ending in .signed.bin"
      screen "26-firmware-current"
    end
  end

  test "Install waits for the changelog, so the list cannot push it from under a tap" do
    in_range a_go
    on_the_shelf do
      connect_device
      page.execute_script(<<~JS)
        const fetchNow = window.fetch
        let release
        const released = new Promise(resolve => release = resolve)
        window.releaseShelf = release
        window.fetch = (url, options) => String(url).includes("/briefing/firmwares") ? released.then(() => fetchNow(url, options)) : fetchNow(url, options)
      JS
      click_link "Firmware"
      assert_button "Install 0.1.0+1765", disabled: true
      assert_no_selector ".firmware-changes"

      page.execute_script("window.releaseShelf()")
      assert_selector ".firmware-changes", text: "0.1.0+1765"
      assert_button "Install 0.1.0+1765", disabled: false
    end
  end

  test "an install refused on the glass says so, and Try again asks on a fresh link" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765"
      assert_glass "FIRMWARE"
      page.execute_script("#{unit("00012A")}.refuse()")
      assert_selector ".unit-notes", text: "Refused on the device. Nothing changed. Reconnect before the device can ask again."
      assert_no_button "Install 0.1.0+1765"
      screen "27-firmware-refused"

      click_button "Try again"
      assert_glass "FIRMWARE"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status.is-good", text: "Running 0.1.0+1765.", wait: 20
    end
  end

  test "the USB drive is one disclosure away, and asked on the glass" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_selector ".firmware-changes", text: "0.1.0+1765"
      find(".firmware-recovery summary").click
      click_button "Restart into the USB drive"
      assert_glass "RECOVERY"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "The device is now a USB drive named TECHOBOOT"
      assert_no_button "Restart into the USB drive"
      screen "28-firmware-usb-drive"

      within(".unit") { click_button "Connect" }
      assert_selector ".unit-facts", text: "Connected"
      assert_equal 1, page.evaluate_script("fakeFleet.asked.length")
    end
  end

  test "a Bravo's USB drive is the X1, opened from its button, never a T-Echo's TECHOBOOT" do
    in_range a_bravo
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_selector ".firmware-changes", text: "0.1.0+1765"
      find(".firmware-recovery summary").click
      assert_selector ".firmware-recovery .note", text: "hold its button, plug it into a computer"
      click_button "Restart into the USB drive"
      assert_selector ".glass-lamp", text: "The LED above the button blinks green fast."
      page.execute_script("#{unit("3F2A")}.press()")
      assert_selector ".firmware-status", text: "The device is now a USB drive named X1"
      assert_no_text "TECHOBOOT"
      assert_no_text "RESET"
    end
  end

  test "the glass asks for an install even when its controller registers last" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_button "Install 0.1.0+1765"
      page.execute_script(<<~JS)
        window.failures = []
        addEventListener("stimulus:failed", ({ detail }) => failures.push(detail.error.message))
        const identifiers = ["unit", "firmware", "glass"]
        const definitions = identifiers.map(identifier => Stimulus.router.modulesByIdentifier.get(identifier).definition)
        Stimulus.unload(identifiers)
        Stimulus.load(definitions)
      JS
      click_button "Install 0.1.0+1765"
      assert_selector ".glass-press", text: "Press the Go's button."
      assert_empty page.evaluate_script("failures")
    end
  end

  test "the firmware page keeps the file picker when the published list is unavailable" do
    in_range a_go
    replay_until_reset "github/unavailable"
    visit "/briefing"
    click_button "Connect a device"
    assert_selector ".aircraft-row", text: "F-JXYZ"
    click_link "Firmware"
    assert_selector "#firmware_shelf p.note", text: "The published firmware list is unavailable.", visible: :all
    find(".firmware-other summary").click
    assert_text "The published firmware list is unavailable. Choose a file instead."
    assert_field "Or a file ending in .signed.bin"
  end

  test "a battery too low to install is said once, before the install and after the device refuses it" do
    in_range a_go(battery: 8, wentDarkFlat: true)
    on_the_shelf do
      connect_device
      click_link "Firmware"
      assert_selector ".unit-message span", count: 1, text: "The battery is too low to install. Charge it first."
      screen "29a-firmware-battery-low"

      click_button "Install 0.1.0+1765"
      assert_selector ".unit-message span", count: 1, text: "The battery is too low to install. Charge it first."
      assert_no_selector ".unit-notes p"
    end
  end

  test "a link that drops during the upload is said on the firmware page, with its reconnect" do
    in_range a_go(mtu: 498, holds: %w[upload])
    on_the_shelf do
      connect_device
      click_link "Firmware"
      click_button "Install 0.1.0+1765"
      page.execute_script("#{unit("00012A")}.press()")
      assert_selector ".firmware-status", text: "Sending 0.1.0+1765"

      page.execute_script("#{unit("00012A")}.drop()")
      assert_selector ".unit-notes", text: "The connection dropped during the upload. Bring the device closer and reconnect. The upload resumes where it stopped."
      assert_button "Connect"
    end
  end

  test "a device that does not answer the firmware page's connect is said so there" do
    in_range a_go
    on_the_shelf do
      connect_device
      click_link "Firmware"
      page.execute_script("Object.assign(#{unit("00012A")}, { answers: false }).drop()")
      within(".unit") { click_button "Connect" }
      assert_selector ".unit-notes", text: "The device did not answer. Check it is switched on, close by, and not connected elsewhere or paired in Bluetooth settings, then connect again."
      assert_no_selector ".fleet-notice"
    end
  end
end
