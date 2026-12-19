require "test_helper"

class CaptureTest < ActiveSupport::TestCase
  test "a capture reads its session, records and firmware off its own lines" do
    capture = Capture.create!(device: "go-00012a", browser: "01AZ018Z", profile: "power_run", body: capture_body(records: 960))

    assert_equal [ 1785628800, 960, "0.4.1+1702" ], [ capture.session, capture.records, capture.firmware ]
    assert_equal capture_body(records: 960).bytesize, capture.bytes
    assert_equal "go-00012a-1785628800.ndjson.gz", capture.filename
  end

  test "a capture names the panel its unit last reported, and none for a unit that reported none" do
    units(:bound).record_panel("002840201000400100000000000000000000000000")

    named = Capture.create!(device: units(:bound).slug, profile: "screen", body: capture_body(profile: "screen"))
    unnamed = Capture.create!(device: "go-00012a", profile: "screen", body: capture_body(profile: "screen"))

    assert_equal "000040201000400100000000000000000000000000", named.panel
    assert_nil unnamed.panel
  end

  test "a full or Mode S capture is kept 13 months and a power or flight run 25" do
    freeze_time do
      full = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))
      mode_s = Capture.create!(device: "bravo-3f2a", profile: "mode_s", body: capture_body(profile: "mode_s"))
      run = Capture.create!(device: "bravo-3f2a", profile: "flight_run", body: capture_body(profile: "flight_run"))

      assert_equal 13.months.from_now, full.kept_until
      assert_equal 13.months.from_now, mode_s.kept_until
      assert_equal 25.months.from_now, run.kept_until
    end
  end

  test "a screen test is kept 25 months, since it holds no position, with the score its pilot gave each way" do
    freeze_time do
      capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "stock" => "grey", "lilygo" => "black" },
        body: capture_body(profile: "screen"))

      assert_equal 25.months.from_now, capture.kept_until
      assert_equal({ "stock" => "grey", "lilygo" => "black" }, capture.reload.scores)
    end
  end

  test "scores on another profile, or naming a way or a score the screen test does not have, are refused" do
    assert_not Capture.new(device: "go-00012a", profile: "full", scores: { "stock" => "grey" }, body: capture_body(profile: "full")).valid?
    [ { "sideways" => "grey" }, { "stock" => "pink" }, [ "grey" ] ].each do |scores|
      assert_not Capture.new(device: "go-00012a", profile: "screen", scores:, body: capture_body(profile: "screen")).valid?
    end
    assert Capture.new(device: "go-00012a", profile: "screen", body: capture_body(profile: "screen")).valid?
  end

  test "a screen test keeps what its pilot saw on each way beside the score" do
    seen = { "vcom" => { "first" => "gradient", "trend" => "darker", "numbers" => "missing", "white" => "patterned",
                         "reference" => "lighter", "note" => "The numbers never showed." } }
    capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "vcom" => "black" }, observations: seen,
      body: capture_body(profile: "screen"))

    assert_equal seen, capture.reload.observations
  end

  test "observations on another profile, or naming a way, a question or an answer the screen test does not have, are refused" do
    assert_not Capture.new(device: "go-00012a", profile: "full", observations: { "stock" => { "first" => "grey" } }, body: capture_body(profile: "full")).valid?
    [ { "sideways" => { "first" => "grey" } }, { "stock" => { "colour" => "grey" } }, { "stock" => { "first" => "gone" } },
      { "stock" => { "trend" => "maybe" } }, { "stock" => { "numbers" => "gone" } }, { "stock" => { "white" => "black" } },
      { "stock" => { "reference" => "gone" } },
      { "stock" => { "note" => "x" * 501 } }, { "stock" => "grey" }, [ "grey" ] ].each do |observations|
      assert_not Capture.new(device: "go-00012a", profile: "screen", observations:, body: capture_body(profile: "screen")).valid?, observations.inspect
    end
    assert Capture.new(device: "go-00012a", profile: "screen", observations: { "stock" => { "first" => "faint", "note" => "x" * 500 } },
      body: capture_body(profile: "screen")).valid?
  end

  test "the greyed question, which mixed the block with the white, is refused now that trend and white ask them apart" do
    assert_not Capture.new(device: "go-00012a", profile: "screen", observations: { "lilygo" => { "greyed" => "yes" } },
      body: capture_body(profile: "screen")).valid?
  end

  test "a screen test from firmware that draws no reference square is kept without the reference answer" do
    seen = { "stock" => { "first" => "grey", "trend" => "same", "numbers" => "same", "white" => "clean" } }

    assert Capture.new(device: "go-00012a", profile: "screen", scores: { "stock" => "black" }, observations: seen,
      body: capture_body(profile: "screen")).valid?
  end

  test "a screen test stored with the greyed question reads back as it was" do
    capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "lilygo" => "black" }, body: capture_body(profile: "screen"))
    capture.update_column :observations, { "lilygo" => { "first" => "grey", "greyed" => "yes", "numbers" => "same" } }

    assert_equal({ "first" => "grey", "greyed" => "yes", "numbers" => "same" }, capture.reload.observations["lilygo"])
  end

  test "a screen test keeps how its run ended and the last way the device showed, off its own screen_test line" do
    capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "stock" => "grey", "held" => "black" },
      body: capture_body(profile: "screen", screen_test: { outcome: "stopped", step: "held", variants: 1 }))

    assert_equal [ "stopped", "held" ], capture.reload.values_at(:screen_outcome, :screen_reached)
  end

  test "a score or an observation for a way the device never showed is refused" do
    held = capture_body(profile: "screen", screen_test: { outcome: "alarm", step: "held", variants: 1 })
    electrical = capture_body(profile: "screen", screen_test: { outcome: "stopped", step: "electrical", variants: 0 })

    assert_not Capture.new(device: "go-00012a", profile: "screen", scores: { "split" => "grey" }, body: held).valid?
    assert_not Capture.new(device: "go-00012a", profile: "screen", observations: { "vcom" => { "first" => "grey" } }, body: held).valid?
    assert_not Capture.new(device: "go-00012a", profile: "screen", scores: { "stock" => "grey" }, body: electrical).valid?
    assert Capture.new(device: "go-00012a", profile: "screen", scores: { "stock" => "grey", "held" => "black" }, body: held).valid?
  end

  test "a screen test that ran the six new drives keeps lilygo_fast and rested, and refuses legacy drives it never showed" do
    variants = %w[stock held split lilygo lilygo_fast rested]
    body = capture_body(profile: "screen", panel_variants: variants, screen_test: { outcome: "finished", step: "rested", variants: 6 })
    capture = Capture.create!(device: "go-00012a", profile: "screen",
      scores: { "lilygo_fast" => "black", "rested" => "grey" },
      observations: { "rested" => { "first" => "black", "trend" => "same" } }, body:)

    assert_equal [ "finished", "rested" ], capture.reload.values_at(:screen_outcome, :screen_reached)
    assert_equal variants, capture.screen_ways_shown
    assert_equal({ "lilygo_fast" => "black", "rested" => "grey" }, capture.scores)

    %w[vcom reink reink5].each do |omitted|
      assert_not Capture.new(device: "go-00012a", profile: "screen", scores: { omitted => "black" }, body:).valid?, omitted
    end
  end

  test "a six-drive test without panel_variant lines infers the six-drive playlist for lilygo_fast and rested" do
    fast = capture_body(profile: "screen", screen_test: { outcome: "stopped", step: "lilygo_fast", variants: 4 })
    rested = capture_body(profile: "screen", screen_test: { outcome: "finished", step: "rested", variants: 6 })

    assert Capture.new(device: "go-00012a", profile: "screen", scores: { "lilygo" => "black", "lilygo_fast" => "grey" }, body: fast).valid?
    assert_not Capture.new(device: "go-00012a", profile: "screen", scores: { "rested" => "black" }, body: fast).valid?
    assert_not Capture.new(device: "go-00012a", profile: "screen", scores: { "vcom" => "black" }, body: rested).valid?
  end

  test "a six-drive test stopped mid-lilygo allows lilygo and refuses vcom, even when answered after reload" do
    body = capture_body(profile: "screen", panel_variants: %w[stock held split], screen_test: { outcome: "alarm", step: "lilygo", variants: 3 })
    capture = Capture.create!(device: "go-00012a", browser: "01AZ018Z", profile: "screen", body:)
    reloaded = Capture.find(capture.id)

    assert_equal %w[stock held split lilygo], reloaded.screen_ways_shown
    assert_not reloaded.answer(scores: { "vcom" => "black" }, observations: nil)
    assert reloaded.answer(scores: { "stock" => "grey", "lilygo" => "black" }, observations: nil)
  end

  test "a screen test that ran the seven drives keeps the scores and answers of both re-ink drives" do
    body = capture_body(profile: "screen", screen_test: { outcome: "finished", step: "reink5", variants: 7 })
    capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "reink" => "black", "reink5" => "grey" },
      observations: { "reink5" => { "first" => "black", "trend" => "lighter" } }, body:)

    assert_equal [ "finished", "reink5" ], capture.reload.values_at(:screen_outcome, :screen_reached)
    assert_equal({ "reink" => "black", "reink5" => "grey" }, capture.scores)
  end

  test "a test from a Go that runs five drives refuses a score for a re-ink drive it never showed" do
    body = capture_body(profile: "screen", screen_test: { outcome: "finished", step: "lilygo", variants: 5 })

    assert_not Capture.new(device: "go-00012a", profile: "screen", scores: { "reink" => "black" }, body:).valid?
    assert Capture.new(device: "go-00012a", profile: "screen", scores: { "lilygo" => "black" }, body:).valid?
  end

  test "a screen test keeps how long one refresh of each loaded table took, per temperature and mode" do
    capture = Capture.create!(device: "go-00012a", profile: "screen", body: capture_body(profile: "screen", panel_loads: timed_panel_loads))

    assert_equal({ "-10 C" => { "mode1" => 3810, "mode2" => 520 }, "50 C" => { "mode1" => 2600, "mode2" => 500 },
                   "sensed 23.1 C" => { "mode1" => 2900, "mode2" => 500 } }, capture.reload.refresh_times)
  end

  test "a screen test from firmware that times no refresh keeps no refresh times" do
    loads = timed_panel_loads.map { it.except(:refresh_ms) }

    assert_nil Capture.create!(device: "go-00012a", profile: "screen", body: capture_body(profile: "screen", panel_loads: loads)).refresh_times
  end

  test "a body that is not a gzipped capture session, or names another profile, is refused" do
    assert_not Capture.new(device: "go-00012a", profile: "full", body: "not gzip").valid?
    assert_not Capture.new(device: "go-00012a", profile: "full", body: capture_body(profile: "full", note_type: "flight")).valid?
    assert_not Capture.new(device: "go-00012a", profile: "full", body: capture_body(profile: "power_run")).valid?
    assert_not Capture.new(device: "activate-3f2a", profile: "full", body: capture_body(profile: "full")).valid?
  end

  test "a boot record whose version is not four unsigned numbers keeps the capture without a firmware" do
    [ "x" * 1000, -1, 2**32, 1.5, [ 1702 ] ].each do |firmware_build|
      capture = Capture.create!(device: "go-00012a", profile: "power_run", body: capture_body(firmware_build:))

      assert_nil capture.firmware
    end
  end

  test "a body past the ceiling is refused" do
    capture = Capture.new(device: "go-00012a", profile: "full", body: capture_body(profile: "full") + "x" * Capture::MAX_BYTES)
    assert_not capture.valid?
    assert capture.errors.of_kind?(:bytes, :less_than_or_equal_to)
  end

  test "a screen test whose inflated body runs past the byte or line ceiling is refused" do
    header = [
      { type: "session", log: "diagnostics", session: 1785628800, records: 3000, closed: true, truncated: false },
      { log: "diagnostics", session: 1785628800, type: "boot", firmware_major: 0, firmware_minor: 4, firmware_revision: 1,
        firmware_build: 1702, profile: "screen" }
    ].map { "#{it.to_json}\n" }.join

    byte_heavy = ActiveSupport::Gzip.compress(header + ("{\"type\":\"pad\",\"v\":\"#{"a" * 1000}\"}\n" * 600))
    line_heavy = ActiveSupport::Gzip.compress(header + ("{}\n" * 2_100))

    [ byte_heavy, line_heavy ].each do |body|
      capture = Capture.new(device: "go-00012a", profile: "screen", body:)
      assert_not capture.valid?
      assert capture.errors.of_kind?(:body, :too_large)
    end
  end

  test "pruning deletes the captures past their keeping, and only those" do
    kept = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))
    expired = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))
    expired.update_column :kept_until, 1.minute.ago

    Capture.prune

    assert Capture.exists?(kept.id)
    assert_not Capture.exists?(expired.id)
  end

  test "a capture received is an event with its device and what it holds" do
    capture = Capture.create!(device: "bravo-3f2a", profile: "power_run", body: capture_body)

    event = Event.find_by!(name: "capture.received")
    assert_equal "bravo-3f2a", event.device
    assert_equal({ "capture_id" => capture.id, "profile" => "power_run", "session" => 1785628800, "records" => 2,
                   "bytes" => capture.bytes, "firmware" => "0.4.1+1702", "device" => "bravo-3f2a" }, event.payload)
  end

  test "a note's line breaks count once, as the textarea counted them, though the browser sends each as CRLF" do
    note = ([ "x" * 99 ] * 5).join("\r\n")
    capture = Capture.create!(device: "go-00012a", profile: "screen", observations: { "stock" => { "note" => note } },
      body: capture_body(profile: "screen"))

    assert_equal 499, capture.reload.observations["stock"]["note"].length
  end

  test "a screen test received names the score and what its pilot saw on each way" do
    Capture.create!(device: "go-00012a", profile: "screen", scores: { "held" => "black" }, observations: { "held" => { "trend" => "darker" } },
      body: capture_body(profile: "screen"))

    payload = Event.find_by!(name: "capture.received").payload
    assert_equal [ { "held" => "black" }, { "held" => { "trend" => "darker" } } ], payload.values_at("scores", "observations")
  end

  test "a screen test answered after it arrived is an event with the answers, and answers left out keep the ones it holds" do
    capture = Capture.create!(device: "go-00012a", browser: "01AZ018Z", profile: "screen", body: capture_body(profile: "screen"))
    again = Capture.new(device: "go-00012a", browser: "01AZ018Z", profile: "screen", scores: { "held" => "grey" },
      body: capture_body(profile: "screen"))

    assert_not again.save
    assert_equal capture, again.sent_before
    assert capture.answer(scores: { "held" => "grey" }, observations: nil)
    assert capture.answer(scores: nil, observations: nil)

    payload = Event.find_by!(name: "capture.answered").payload
    assert_equal [ capture.id, { "held" => "grey" } ], payload.values_at("capture_id", "scores")
    assert_equal 1, Event.where(name: "capture.answered").count
    assert_equal({ "held" => "grey" }, capture.reload.scores)
  end

  test "a capture that reuses a session number for other contents is a capture of its own, and keeps its answers apart" do
    first = Capture.create!(device: "go-00012a", browser: "01AZ018Z", profile: "screen", scores: { "stock" => "black" },
      body: capture_body(profile: "screen", records: 50))
    reused = Capture.new(device: "go-00012a", browser: "01AZ018Z", profile: "screen", scores: { "stock" => "gone" },
      body: capture_body(profile: "screen", records: 55))

    assert reused.save
    assert_nil reused.sent_before
    assert_equal [ [ 50, { "stock" => "black" } ], [ 55, { "stock" => "gone" } ] ],
      Capture.order(:id).map { [ it.records, it.scores ] }
    assert_equal first, Capture.new(device: "go-00012a", browser: "01AZ018Z", profile: "screen",
      body: capture_body(profile: "screen", records: 50)).tap(&:save).sent_before
  end

  test "a capture of another session, device or browser was never sent before" do
    Capture.create!(device: "go-00012a", browser: "01AZ018Z", profile: "screen", body: capture_body(profile: "screen"))

    [ { session: 1785628801 }, { device: "go-00012b" }, { browser: "02BY029Y" } ].each do |other|
      capture = Capture.new(device: other.fetch(:device, "go-00012a"), browser: other.fetch(:browser, "01AZ018Z"), profile: "screen",
        body: capture_body(profile: "screen", session: other.fetch(:session, 1785628800)))

      assert capture.save
      assert_nil capture.sent_before
    end
  end

  test "a screen test received names how its run ended and the last way the device showed" do
    Capture.create!(device: "go-00012a", profile: "screen",
      body: capture_body(profile: "screen", screen_test: { outcome: "finished", step: "lilygo", variants: 5 }))

    payload = Event.find_by!(name: "capture.received").payload
    assert_equal [ "finished", "lilygo" ], payload.values_at("screen_outcome", "screen_reached")
  end

  test "the daily cap stops new captures past the count or byte ceiling, and resets the next day" do
    capture = Capture.create!(device: "go-00012a", profile: "full", body: capture_body(profile: "full"))
    assert_not Capture.daily_cap_reached?(100)

    capture.update_column :bytes, Capture::DAILY_MAX_BYTES - 10
    assert_not Capture.daily_cap_reached?(10)
    assert Capture.daily_cap_reached?(11)

    capture.update_column :created_at, 1.day.ago
    assert_not Capture.daily_cap_reached?(100)

    now = Time.current
    rows = Capture::DAILY_MAX_COUNT.times.map do |i|
      { device: "go-00012a", profile: "power_run", session: 1785628800 + i, records: 2, bytes: 100,
        body: capture_body, kept_until: 1.year.from_now, created_at: now, updated_at: now }
    end
    Capture.insert_all!(rows)

    assert Capture.daily_cap_reached?(1)
  end
end
