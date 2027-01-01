require "test_helper"

class Event::ReviewTest < ActiveSupport::TestCase
  test "a browser whose last step was a failure is stranded, and one that recovered is not" do
    journey "STUCK000", "device.connected", 3.minutes.ago
    journey "STUCK000", "device.noticed", 2.minutes.ago, key: "link_lost"
    journey "FINE0000", "device.noticed", 3.minutes.ago, key: "link_lost"
    journey "FINE0000", "device.connected", 2.minutes.ago
    journey "SAVED000", "device.noticed", 2.minutes.ago, key: "saved"
    journey "CHOOSER0", "bluetooth.chooser_closed", 1.minute.ago, filter: "new"

    stranded = Event::Review.new.stranded

    assert_equal 2, stranded[:count]
    assert_equal({ "bluetooth.chooser_closed new" => 1, "device.noticed link_lost" => 1 }, stranded[:by_reason])
    assert_equal %w[CHOOSER0 STUCK000], stranded[:latest].pluck(:browser)
  end

  test "a task that ended on its result is granted, and its pilot is not stranded" do
    journey "SAVED000", "device.task_started", 4.minutes.ago, task: "set"
    journey "SAVED000", "device.task_ended", 3.minutes.ago, task: "set", outcome: "saved"
    journey "PAIRED00", "device.task_started", 4.minutes.ago, task: "pair"
    journey "PAIRED00", "device.task_ended", 3.minutes.ago, task: "pair", outcome: "paired"
    journey "PAIRED00", "device.noticed", 2.minutes.ago, key: "paired"
    journey "REFUSED0", "device.task_started", 4.minutes.ago, task: "set"
    journey "REFUSED0", "device.task_ended", 3.minutes.ago, task: "set", outcome: "refused_on_device"

    review = Event::Review.new

    assert_equal({ started: 2, granted: 1, refused: { "refused_on_device" => 1 } }, review.tasks["set"])
    assert_equal({ started: 1, granted: 1, refused: {} }, review.tasks["pair"])
    assert_equal %w[REFUSED0], review.stranded[:latest].pluck(:browser)
  end

  test "a screen test the Go started is a granted capture, and its pilot is not stranded" do
    journey "SCREEN00", "device.task_started", 4.minutes.ago, task: "capture", profile: "screen"
    journey "SCREEN00", "device.task_ended", 3.minutes.ago, task: "capture", outcome: "screen_test_armed"
    journey "SCREEN00", "device.noticed", 3.minutes.ago, key: "screen_test_armed"

    review = Event::Review.new

    assert_equal({ started: 1, granted: 1, refused: {} }, review.tasks["capture"])
    assert_equal 0, review.stranded[:count]
  end

  test "setups over USB count the browsers that reached each step, the notices they read and why they moved to a phone" do
    journey "CLOSED00", "installer.stepped", 9.minutes.ago, phase: "choosing_port"
    journey "CLOSED00", "installer.noticed", 8.minutes.ago, key: "port_closed"
    journey "CLOSED00", "installer.stepped", 7.minutes.ago, phase: "choosing_port"
    journey "CLOSED00", "installer.noticed", 6.minutes.ago, key: "port_closed"
    journey "PHONE000", "installer.stepped", 9.minutes.ago, phase: "choosing_port"
    journey "PHONE000", "installer.port_chosen", 8.minutes.ago, firmware: "meshtastic"
    journey "PHONE000", "installer.drive_chosen", 7.minutes.ago, product: "go"
    journey "PHONE000", "installer.wrote", 6.minutes.ago, product: "go"
    journey "PHONE000", "installer.handed_off", 5.minutes.ago, cause: "adapter"
    journey "DONE0000", "installer.stepped", 9.minutes.ago, phase: "choosing_port"
    journey "DONE0000", "installer.port_chosen", 8.minutes.ago, firmware: "bootloader"
    journey "DONE0000", "installer.drive_chosen", 7.minutes.ago, product: "go"
    journey "DONE0000", "installer.wrote", 6.minutes.ago, product: "go"
    journey "DONE0000", "installer.verified", 5.minutes.ago, product: "go"
    journey "DONE0000", "installer.finished", 4.minutes.ago, kind: "go"

    review = Event::Review.new

    assert_equal({ started: 3, port_chosen: 2, drive_chosen: 2, wrote: 2, verified: 1, finished: 1 }, review.setups[:browsers])
    assert_equal({ "port_closed" => 2 }, review.setups[:noticed])
    assert_equal({ "adapter" => 1 }, review.setups[:handed_off])
    assert_equal [ 3, 1 ], review.headline.values_at(:setups_started, :setups_finished)
  end

  test "a setup that stopped on a notice leaves its browser stranded, and one that went on after it does not" do
    journey "CLOSED00", "installer.noticed", 3.minutes.ago, key: "port_closed"
    journey "RETRIED0", "installer.noticed", 3.minutes.ago, key: "port_closed"
    journey "RETRIED0", "installer.port_chosen", 2.minutes.ago, firmware: "bootloader"

    stranded = Event::Review.new.stranded

    assert_equal({ "installer.noticed port_closed" => 1 }, stranded[:by_reason])
    assert_equal %w[CLOSED00], stranded[:latest].pluck(:browser)
  end

  test "installs count those started, those that came back on the new version, and the causes of those that did not" do
    journey "BROWSER0", "device.task_started", 30.minutes.ago, task: "install"
    journey "BROWSER0", "device.task_started", 20.minutes.ago, task: "install"
    journey "BROWSER0", "device.installed", 25.minutes.ago, lasted_ms: 240_000
    journey "BROWSER0", "device.install_reported", 10.minutes.ago, cause: "probation_failed"

    installs = Event::Review.new.installs

    assert_equal [ 2, 1 ], installs.values_at(:started, :installed)
    assert_equal 4.0, installs[:minutes][:p50]
    assert_equal({ "probation_failed" => 1 }, installs[:failed_by_cause])
  end

  test "links that dropped unasked are counted by phase, beside the reasons the units gave" do
    journey "BROWSER0", "device.disconnected", 30.minutes.ago, phase: "ready", expected: false
    journey "BROWSER0", "device.disconnected", 20.minutes.ago, phase: "uploading", expected: false
    journey "BROWSER0", "device.disconnected", 15.minutes.ago, phase: "ready", expected: true
    journey "BROWSER0", "device.drop_reported", 10.minutes.ago, reason: "timeout", code: 8

    devices = Event::Review.new.devices

    assert_equal({ "ready" => 1, "uploading" => 1 }, devices[:dropped_by_phase])
    assert_equal({ "uploading" => 1 }, devices[:dropped_while_busy])
    assert_equal({ "timeout" => 1 }, devices[:drop_reasons])
  end

  test "a failed install is counted once however often its unit reports it, and a second try of the same image counts again" do
    report = { cause: "slot_damaged", from: "0.1.0+1677", to: "0.1.0+1693" }
    journey "BROWSER0", "device.install_reported", 40.minutes.ago, **report, tried: "0.1.0+1693"
    journey "BROWSER0", "device.install_reported", 38.minutes.ago, **report
    journey "BROWSER0", "device.install_reported", 20.minutes.ago, **report
    journey "BROWSER0", "device.install_reported", 10.minutes.ago, **report, tried: "0.1.0+1693"
    journey "BROWSER0", "device.install_reported", 5.minutes.ago, cause: "bootloader_refused", from: "0.1.0+1677", to: "0.1.0+1701"

    assert_equal({ "slot_damaged" => 2, "bootloader_refused" => 1 }, Event::Review.new.installs[:failed_by_cause])
  end

  test "browsers are counted once, and those without Bluetooth by browser and system" do
    journey "IPHONE00", "browser.opened", 2.days.ago, bluetooth: false, browser_name: "Safari", os_name: "iOS"
    journey "IPHONE00", "browser.opened", 1.day.ago, bluetooth: false, browser_name: "Safari", os_name: "iOS"
    journey "ANDROID0", "browser.opened", 1.day.ago, bluetooth: true, standalone: true, browser_name: "Chrome", os_name: "Android"

    browsers = Event::Review.new.browsers

    assert_equal [ 2, 1, 1 ], browsers.values_at(:total, :installed_app, :without_bluetooth)
    assert_equal({ "Safari on iOS" => 1 }, browsers[:without_bluetooth_on])
  end

  test "agents' calls are counted by tool, and the sessions they open apart from them" do
    2.times { answered "initialize" }
    answered "notifications/initialized"
    answered "tools/list"
    2.times { answered "tools/call", tool: "list_errors" }
    answered "tools/call", tool: "get_insights"

    assert_equal({ sessions: 2, calls: { "list_errors" => 2, "get_insights" => 1 } }, Event::Review.new.agents)
  end

  test "the public MCP server's calls are counted apart from the admins' agents" do
    answered "initialize", path: "/mcp"
    2.times { answered "tools/call", tool: "search_pages", path: "/mcp" }
    answered "tools/call", tool: "list_errors"

    assert_equal({ sessions: 1, calls: { "search_pages" => 2 } }, Event::Review.new.connectors)
    assert_equal({ sessions: 0, calls: { "list_errors" => 1 } }, Event::Review.new.agents)
  end

  test "the daily cap is compared with the busiest day, and a cap under twice it is advised up to three times it" do
    freeze_time
    3.times { Event.create!(name: "unit.enrolled", occurred_at: 2.days.ago) }
    Event.create!(name: "unit.enrolled", occurred_at: 1.day.ago)

    assert_equal({ cap: 50, busiest_day: 3, covers: 16.7 }, Event::Review.new.daily_cap)

    Activation::Cap.current.update!(new_units_per_day: 5)
    assert_equal "raise it to 9: it covers less than 2 times the busiest day", Event::Review.new.daily_cap[:advice]
  end

  test "a period with no new unit gives no advice on the daily cap" do
    assert_equal({ cap: 50, busiest_day: 0 }, Event::Review.new.daily_cap)
  end

  test "a device confirmed by device.installed after a probation read is not counted as unconfirmed" do
    journey "PILOT001", "device.read", 10.minutes.ago, device: "go-000009", running: "0.8.5+3795", image: "probation"
    journey "PILOT001", "device.installed", 9.minutes.ago, device: "go-000009", from: "0.8.4+3552", to: "0.8.5+3795"

    journey "PILOT002", "device.read", 10.minutes.ago, device: "go-00000c", running: "0.8.4+3552", image: "probation"

    journey "PILOT003", "device.installed", 20.minutes.ago, device: "go-000001", from: "0.8.4+3552", to: "0.8.5+3795"
    journey "PILOT003", "device.read", 10.minutes.ago, device: "go-000001", running: "0.8.5+4003", image: "probation"

    journey "PILOT004", "device.installed", 20.minutes.ago, device: "go-000002", from: "0.8.4+3552", to: "0.8.5+3795"
    journey "PILOT004", "device.read", 10.minutes.ago, device: "go-000002", running: "0.8.5+3795", image: "probation"

    freeze_time do
      journey "PILOT005", "device.read", Time.current, device: "go-000003", running: "0.8.5+3795", image: "probation"
      journey "PILOT005", "device.installed", Time.current, device: "go-000003", from: "0.8.4+3552", to: "0.8.5+3795"
    end

    firmware = Event::Review.new.firmware

    assert_equal({ "probation" => 3 }, firmware[:images_not_confirmed])
    assert_equal({ "0.8.5+3795" => 3, "0.8.4+3552" => 1, "0.8.5+4003" => 1 }, firmware[:running])
  end

  test "requests count 5xx responses by action and status, alongside the slowest actions" do
    request_completed "Releases::AssetsController", "show", status: 502, duration_ms: 420.5
    request_completed "Releases::AssetsController", "show", status: 502, duration_ms: 410.0
    request_completed "Briefing::ReleasesController", "show", status: 503, duration_ms: 120.0
    request_completed "Content::PagesController", "show", status: 200, duration_ms: 15.0
    request_completed "Content::PagesController", "show", status: 404, duration_ms: 5.0

    requests = Event::Review.new.requests

    assert_equal 5, requests[:count]
    assert_equal 3, requests[:server_errors]
    assert_equal({ "Releases::AssetsController#show 502" => 2, "Briefing::ReleasesController#show 503" => 1 }, requests[:server_errors_by_action])
    assert_equal "Releases::AssetsController#show", requests[:slowest_p90_ms].keys.first
    assert_equal 420.5, requests[:slowest_p90_ms]["Releases::AssetsController#show"][:p90]
  end

  test "requests read metrics from a covering index without looking up event rows" do
    request_completed "Content::PagesController", "show", status: 200, duration_ms: 15.0
    request_completed "Briefing::ReleasesController", "show", status: 503, duration_ms: nil

    sql = capture_events_sql { Event::Review.new.requests }.first
    plan = EventsRecord.connection.explain(sql)

    assert_includes plan, "COVERING INDEX index_events_on_request_completed_metrics"
    assert_not_includes plan, "index_events_on_name_and_occurred_at"
  end

  test "jobs count only failed jobs by class using a covering index" do
    2.times { job_completed "Skypost::RefreshNotTrackedListJob", exception_class: "Net::ReadTimeout" }
    job_completed "Analytics::Visit::ComputeJob", exception_class: "RuntimeError"
    3.times { job_completed "Analytics::Visit::ComputeJob" }

    queries = capture_events_sql { @jobs = Event::Review.new.jobs }
    plan = EventsRecord.connection.explain(queries.first)

    assert_equal({ "Skypost::RefreshNotTrackedListJob" => 2, "Analytics::Visit::ComputeJob" => 1 }, @jobs[:failed])
    assert_includes plan, "COVERING INDEX index_events_on_failed_jobs"
    assert_not_includes plan, "index_events_on_name_and_occurred_at"
  end

  private
    def answered(method, tool: nil, path: "/admin/mcp")
      Event.create! name: "mcp.answered", payload: { method:, tool: }.compact, context: { path: }, occurred_at: 1.minute.ago
    end

    def request_completed(controller, action, status:, duration_ms:)
      Event.create! name: "action_controller.request_completed", payload: { controller:, action:, status:, duration_ms: }, occurred_at: 1.minute.ago
    end

    def job_completed(job_class, exception_class: nil)
      Event.create! name: "active_job.completed", payload: { job_class:, exception_class: }.compact, occurred_at: 1.minute.ago
    end

    def journey(browser, name, at, device: "go-00012a", **payload)
      Event.create! name:, payload:, context: { browser:, device: }, occurred_at: at
    end

    def capture_events_sql(&block)
      queries = []
      callback = ->(_name, _start, _finish, _id, payload) { queries << payload[:sql] if payload[:sql]&.start_with?("SELECT") }
      ActiveSupport::Notifications.subscribed(callback, "sql.active_record", &block)
      queries
    end
end
