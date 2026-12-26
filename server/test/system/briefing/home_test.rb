require "application_system_test_case"

class Briefing::HomeTest < ApplicationSystemTestCase
  GO = { slug: "go-00012a", name: "skyBlip Go 00012A", product: "go", tag: 0x3f2a, running: "0.1.0+1000", seen: 1_785_628_800_000, settings: { callsign: "F-JXYZ" } }.freeze
  BRAVO = { slug: "bravo-3f2a", name: "skyBlip Bravo 3F2A", product: "bravo", running: "0.1.0+40", seen: 1_785_628_800_000 }.freeze
  STATION = { slug: "post-000020", name: "skyPost Deck 000020", product: "skypost", variant: "deck", running: "0.8.5+3950", seen: 1_785_628_800_000 }.freeze

  test "an empty Home shows the three products under Add a device, and a card only hints Setup" do
    in_chrome_on "macOS"
    in_range
    plugged_in a_meshtastic_go
    with_installers do
      visit "/briefing"
      assert_link "Add a device"
      assert_selector ".product-card", count: 3
      cards = all(".product-card").map { [ it.find(".product-card-name").text, it.find(".product-card-board").text ] }
      assert_equal [ [ "skyBlip Go", "LilyGO T-Echo" ], [ "skyBlip Bravo", "Seeed MeshTracker X1" ], [ "skyPost Deck", "LilyGO T-Beam Supreme" ] ], cards
      assert page.evaluate_script("[...document.querySelectorAll('.product-card img')].every(image => image.complete && image.naturalWidth > 0)")
      assert_no_text(/not for sale/i)

      go, bravo, deck = all(".product-card").map { it.evaluate_script("(({ top, left, width }) => ({ top, left, width }))(this.getBoundingClientRect())") }
      assert_equal go["top"], bravo["top"]
      assert_operator deck["top"], :>, go["top"]
      assert_equal [ go["left"], go["width"] ], [ deck["left"], deck["width"] ]
      assert_operator find_link("Add a device").evaluate_script("this.getBoundingClientRect().bottom"), :<=, go["top"]
      screen "01-home-empty"

      find(".product-card-link[data-product=skypost]").click
      assert_current_path "/briefing/setup?product=skypost"
      assert_selector ".setup-hint", text: /skyPost Deck\s+LilyGO T-Beam Supreme/
      assert_equal [], page.evaluate_script("fakeUsb.asked")
      assert_equal 0, page.evaluate_script("fakeUsb.restarts")

      click_button "It is plugged in"
      assert_text "Go 3F2A restarted as a USB drive named TECHOBOOT."
    end
  end

  test "the cards stack on a narrow screen" do
    page.current_window.resize_to(360, 800)
    in_range
    visit "/briefing"
    tops = all(".product-card").map { it.evaluate_script("this.getBoundingClientRect().top") }
    assert_equal tops.sort.uniq, tops
    assert_operator page.evaluate_script("document.documentElement.scrollWidth"), :<=, 360
  ensure
    page.current_window.resize_to(*SCREEN_SIZE)
  end

  test "group headings show only when both groups exist, and skyPost stays below skyBlip" do
    in_chrome_on "macOS"
    in_range
    remembering GO, BRAVO, STATION
    on_the_shelf do
      visit "/briefing"
      assert_selector ".fleet-group-title", text: /\AIn the aircraft\z/i
      assert_selector ".fleet-group-title", text: /\AOn the ground\z/i
      assert_equal "In the aircraft", find(".fleet-group[data-group=aircraft] .fleet-group-title").evaluate_script("this.textContent.trim()")
      assert_selector ".fleet-group[data-group=ground] .fleet-unit", text: "skyPost Deck 000020"
      assert_no_selector ".fleet-group[data-group=aircraft] .fleet-unit", text: "skyPost"
      assert_no_selector ".product-picker"
      assert_selector ".fleet-unit[data-slug=post-000020]", text: "Not connected"
      screen "02-home-both-groups"

      remember STATION
      visit "/briefing"
      assert_selector ".fleet-unit", count: 1, text: "skyPost Deck 000020"
      assert_no_selector ".fleet-group-title"
    end
  end

  test "a connected row comes first in its group" do
    in_chrome_on "macOS"
    in_range a_go(name: "skyBlip Go 00012B")
    remembering GO, GO.merge(slug: "go-00012b", name: "skyBlip Go 00012B", tag: 0x5555)
    on_the_shelf do
      visit "/briefing"
      assert_equal %w[go-00012a go-00012b], all(".fleet-list > .fleet-unit").map { it["data-slug"] }
      within(".fleet-unit[data-slug=go-00012b]") { click_button "Connect" }
      assert_current_path "/briefing/devices/go-00012b"
      assert_selector ".fleet-unit.is-linked", text: "Go 00012B"
      assert_selector ".unit-row", text: "0.1.0+1765 is out"
      assert_equal %w[go-00012b go-00012a], all(".fleet-list > .fleet-unit").map { it["data-slug"] }
    end
  end

  test "the only live device opens by itself, on its page or on Setup when it is not activated" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_station(usbLink: true), permitted: true
    on_the_shelf do
      visit "/briefing"
      assert_current_path "/briefing/devices/post-000020"
      assert_selector ".unit-facts", text: "Connected · USB"
    end
  end

  test "the only live device opens Setup at Connect while it is not activated" do
    in_chrome_on "Linux"
    in_range
    without_web_bluetooth
    plugged_in_skyblip a_new_station(usbLink: true), permitted: true
    with_installers do
      visit "/briefing"
      assert_current_path "/briefing/activate"
      assert_selector ".setup-steps [aria-current=step]", text: "Connect"
      assert_text "skyPost 0A44 is connected. Activate it to give it its address and turn its radio on."
      assert_button "Activate"
    end
  end

  private
    def remembering(*records)
      source = "localStorage.getItem('skyblip.devices.v1') ?? localStorage.setItem('skyblip.devices.v1', #{records.to_json.to_json})"
      page.driver.browser.page.command("Page.addScriptToEvaluateOnNewDocument", source:)
    end

    def remember(*records)
      page.execute_script("localStorage.setItem('skyblip.devices.v1', #{records.to_json.to_json})")
    end
end
