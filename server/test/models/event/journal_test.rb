require "test_helper"

class Event::JournalTest < ActiveSupport::TestCase
  include ActiveJob::TestHelper

  BROWSER = "01AZ018Z"

  test "an entry is kept with the keys its event names, each of its type, and the page it came from" do
    travel_to Time.utc(2026, 11, 14, 10) do
      Event::Journal.new(browser: BROWSER, entries: [
        entry("device.noticed", device: "go-00012a", path: "/briefing/devices/go-00012a/firmware?activated=1",
          properties: { key: "link_lost", detail: "GATT Server is disconnected.", phase: "offline", password: "nope", confirmed: "yes" })
      ]).record

      event = Event.sole
      assert_equal({ "key" => "link_lost", "detail" => "GATT Server is disconnected.", "phase" => "offline" }, event.payload)
      assert_equal [ "go-00012a", BROWSER, "/briefing/devices/go-00012a/firmware" ], [ event.device, event.browser, event.context["path"] ]
      assert_equal Time.utc(2026, 11, 14, 10), event.occurred_at
    end
  end

  test "a device read keeps the keys the unit's bootloader verifies, as words" do
    Event::Journal.new(browser: BROWSER, entries: [
      entry("device.read", properties: { key: "88A4BEF5", bootloader_keys: "212602F2 88A4BEF5", track: "release" })
    ]).record

    assert_equal({ "key" => "88A4BEF5", "bootloader_keys" => "212602F2 88A4BEF5", "track" => "release" }, Event.sole.payload)
  end

  test "a device read keeps the bytes the unit's panel answered, as a word" do
    Event::Journal.new(browser: BROWSER, entries: [
      entry("device.read", properties: { panel: "00112233445566778899aabbccddeeff0102030405", imu: "held" })
    ]).record

    assert_equal({ "panel" => "00112233445566778899aabbccddeeff0102030405", "imu" => "held" }, Event.sole.payload)
  end

  test "a pairing read keeps whether the unit is paired, unpaired included, and the tag it holds as a count" do
    Event::Journal.new(browser: BROWSER, entries: [
      entry("device.pairing_read", properties: { product: "go", device_id: "0a0b0c0d0e0f1011", paired: true, paired_tag: 0x3f2a }),
      entry("device.pairing_read", properties: { product: "go", device_id: "0a0b0c0d0e0f1011", paired: false, paired_tag: nil })
    ]).record

    assert_equal [ { "paired" => true, "paired_tag" => 0x3f2a }, { "paired" => false } ],
      Event.order(:id).map { it.payload.slice("paired", "paired_tag") }
  end

  test "a capture's start keeps the profile the page asked for" do
    Event::Journal.new(browser: BROWSER, entries: [
      entry("device.task_started", properties: { task: "capture", profile: "power_run" })
    ]).record

    assert_equal({ "task" => "capture", "profile" => "power_run" }, Event.sole.payload)
  end

  test "chooser picks, connect failure stages and activation retries keep their diagnostic fields" do
    Event::Journal.new(browser: BROWSER, entries: [
      entry("bluetooth.chooser_picked", device: "activate-4c9d", properties: { filter: "activation", lasted_ms: 1200, known: true }),
      entry("device.noticed", device: "activate-4c9d", properties: { key: "unreachable", stage: "gatt", connect_ms: 30100, detail: "Connection attempt failed.", phase: "offline" }),
      entry("activation.retried", device: "activate-4c9d", properties: { reason: "link_lost", automatic: true, last_command: "register" })
    ]).record

    picked, noticed, retried = Event.order(:id)
    assert_equal({ "filter" => "activation", "lasted_ms" => 1200, "known" => true }, picked.payload)
    assert_equal({ "key" => "unreachable", "stage" => "gatt", "connect_ms" => 30100, "detail" => "Connection attempt failed.", "phase" => "offline" }, noticed.payload)
    assert_equal({ "reason" => "link_lost", "automatic" => true, "last_command" => "register" }, retried.payload)
  end

  test "a pending Go and a pending skyPost under one tag are told apart, and the unqualified slug is kept as the Go's" do
    Event::Journal.new(browser: BROWSER, entries: %w[activate-go-3f2a activate-post-3f2a activate-3f2a].map { entry("device.connected", device: it) }).record

    assert_equal %w[activate-go-3f2a activate-post-3f2a activate-go-3f2a], Event.order(:id).map(&:device)
  end

  test "a pending slug of no product, or whose tag is not four digits, names no device" do
    %w[activate-bravo-3f2a activate-router-3f2a activate-go-00012a activate-post-3f activate-3f activate-go-].each do |slug|
      assert_no_match Event::Journal::DEVICE, slug
    end
  end

  test "an entry that arrives twice is kept once" do
    journal = Event::Journal.new(browser: BROWSER, entries: [ entry("device.connected") ])

    2.times { journal.record }

    assert_equal 1, Event.count
  end

  test "an event the browser may not send, an entry without an id, or a journal from no browser is not kept" do
    Event::Journal.new(browser: BROWSER, entries: [ entry("unit_key.revoked"), entry("nothing.at_all"), entry("device.connected", id: "1") ]).record

    assert_equal 0, Event.count
    assert_not Event::Journal.new(browser: "not a code", entries: [ entry("device.connected") ]).valid?
  end

  test "an entry from a clock far ahead is placed now, and one a month old at the oldest the journal keeps" do
    travel_to Time.utc(2026, 11, 14, 10) do
      Event::Journal.new(browser: BROWSER, entries: [
        entry("device.connected", at: "2027-01-01T00:00:00Z"), entry("device.read", at: "2026-01-01T00:00:00Z"), entry("device.noticed", at: "soon")
      ]).record

      assert_equal [ Time.current, 30.days.ago, Time.current ], Event.order(:id).map(&:occurred_at)
    end
  end

  test "an entry from a clock off by more than a minute is placed by the server's clock, and one off by less keeps its time" do
    travel_to Time.utc(2026, 11, 14, 10) do
      Event::Journal.new(browser: BROWSER, sent_at: "2026-11-14T09:00:00Z", entries: [ entry("device.connected", at: "2026-11-14T08:59:00Z") ]).record
      Event::Journal.new(browser: BROWSER, sent_at: "2026-11-14T11:00:00Z", entries: [ entry("device.read", at: "2026-11-14T10:59:00Z") ]).record
      Event::Journal.new(browser: BROWSER, sent_at: "2026-11-14T09:59:30Z", entries: [ entry("device.noticed", at: "2026-11-14T09:59:00Z") ]).record

      assert_equal [ 1.minute.ago, 1.minute.ago, 1.minute.ago ], Event.order(:id).map(&:occurred_at)
    end
  end

  test "a script failure is fingerprinted by its kind, class, message and file, whatever its numbers and asset digest" do
    failure = ->(message, file) { entry("browser.failed", properties: { kind: "error", error: "TypeError", message:, file: }) }
    Event::Journal.new(browser: BROWSER, entries: [
      failure.("Cannot read 'x' of undefined at 12", "/assets/skyblip/update-1a2b3c4d.js"),
      failure.("Cannot read 'y' of undefined at 47", "/assets/skyblip/update-9f8e7d6c.js"),
      failure.("Cannot read 'x' of undefined at 12", "/assets/skyblip/fleet-1a2b3c4d.js")
    ]).record

    first, again, other = Event.order(:id).map(&:fingerprint)
    assert_equal first, again
    assert_not_equal first, other
  end

  test "a unit's read is recorded on the unit once, however often its entry arrives" do
    read = entry("device.read", properties: { product: "bravo", variant: "standard", version: "0.2.0+950", release: true,
      device_id: "0a0b0c0d0e0f1011", bluetooth_tag: 0x1234 })
    journal = Event::Journal.new(browser: BROWSER, entries: [ read ])

    perform_enqueued_jobs { 2.times { journal.record } }

    unit = Unit.find_by!(device_id: "0a0b0c0d0e0f1011")
    assert_equal [ "bravo", "bravo-1234" ], [ unit.product, unit.slug ]
    assert_equal [ [ "0.2.0+950", "read" ] ], unit.firmwares.pluck(:version, :source)
  end

  test "a unit's read is heard when its entry arrives again after its hearing was lost" do
    read = entry("device.read", properties: { product: "bravo", variant: "standard", version: "0.2.0+950", release: true,
      device_id: "0a0b0c0d0e0f1011", bluetooth_tag: 0x1234 })
    journal = Event::Journal.new(browser: BROWSER, entries: [ read ])

    journal.record
    clear_enqueued_jobs
    perform_enqueued_jobs { journal.record }

    assert_equal 1, Event.where(name: "device.read").count
    assert_equal "bravo-1234", Unit.find_by!(device_id: "0a0b0c0d0e0f1011").slug
  end

  test "a number larger than a counter can hold is dropped" do
    huge = 10**400
    Event::Journal.new(browser: BROWSER, entries: [
      entry("device.diagnosed", properties: { dump: { radio: { rx_ok: 4_294_967_295, noise_dbm: -105, tx_ok: huge, rssi: [ 1, huge, -huge, 1.5 ] } } }),
      entry("device.connected", properties: { connect_ms: huge.to_s })
    ]).record

    diagnosed, connected = Event.order(:id).map(&:payload)
    assert_equal({ "radio" => { "rx_ok" => 4_294_967_295, "noise_dbm" => -105, "rssi" => [ 1 ] } }, diagnosed["dump"])
    assert_equal({}, connected)
  end

  private
    def entry(name, id: SecureRandom.uuid, at: "2026-11-14T10:00:00Z", **fields)
      { id:, name:, at:, seq: 1, page: SecureRandom.uuid, **fields }
    end
end
