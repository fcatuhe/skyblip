require "test_helper"

class Briefing::Devices::CapturesControllerTest < ActionDispatch::IntegrationTest
  test "a pilot's capture is kept under the device and the browser that sent it" do
    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "power_run", body: gzipped(capture_body) } },
      headers: { "X-Briefing-Browser" => "01AZ018Z" }

    assert_response :created
    capture = Capture.sole
    assert_equal [ "go-00012a", "01AZ018Z", "power_run" ], [ capture.device, capture.browser, capture.profile ]
    assert_equal capture.kept_until.iso8601, response.parsed_body["kept_until"]
  end

  test "a screen test's scores travel with its upload, and scores on another profile refuse it" do
    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", scores: { stock: "gone", held: "black" }, body: gzipped(capture_body(profile: "screen")) } }

    assert_response :created
    assert_equal({ "stock" => "gone", "held" => "black" }, Capture.sole.scores)

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "power_run", scores: { stock: "gone" }, body: gzipped(capture_body) } }
    assert_response :unprocessable_content
    assert_equal 1, Capture.count
  end

  test "what the pilot saw on each way travels with the screen test, and a question it does not ask, greyed among them, is dropped" do
    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", scores: { vcom: "black" },
        observations: { vcom: { first: "grey", trend: "same", numbers: "missing", white: "clean", reference: "darker",
                                note: "The numbers never showed.",
                                greyed: "yes", colour: "pink" } },
        body: gzipped(capture_body(profile: "screen")) } }

    assert_response :created
    assert_equal({ "vcom" => { "first" => "grey", "trend" => "same", "numbers" => "missing", "white" => "clean",
                               "reference" => "darker", "note" => "The numbers never showed." } }, Capture.sole.observations)
  end

  test "the answers sent after a screen test land on the capture the same browser sent, and a send without answers keeps them" do
    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", body: gzipped(capture_body(profile: "screen")) } }, headers: { "X-Briefing-Browser" => "01AZ018Z" }
    assert_response :created

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", scores: { stock: "gone" }, observations: { stock: { first: "faint" } },
        body: gzipped(capture_body(profile: "screen")) } }, headers: { "X-Briefing-Browser" => "01AZ018Z" }
    assert_response :ok

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", body: gzipped(capture_body(profile: "screen")) } }, headers: { "X-Briefing-Browser" => "01AZ018Z" }
    assert_response :ok

    capture = Capture.sole
    assert_equal [ { "stock" => "gone" }, { "stock" => { "first" => "faint" } } ], [ capture.scores, capture.observations ]
  end

  test "another browser sending the same session keeps a capture of its own, and answers it cannot give are refused" do
    2.times do |index|
      post briefing_device_captures_path(device_slug: "go-00012a"),
        params: { capture: { profile: "screen", scores: { stock: "grey" }, body: gzipped(capture_body(profile: "screen")) } },
        headers: { "X-Briefing-Browser" => [ "01AZ018Z", "02BY029Y" ][index] }
      assert_response :created
    end

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", scores: { stock: "pink" }, body: gzipped(capture_body(profile: "screen")) } },
      headers: { "X-Briefing-Browser" => "01AZ018Z" }
    assert_response :unprocessable_content
    assert_equal [ { "stock" => "grey" } ] * 2, Capture.order(:id).map(&:scores)
  end

  test "a body that is no capture session is refused, and nothing is kept" do
    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "full", body: gzipped("not a capture") } }

    assert_response :unprocessable_content
    assert_equal 0, Capture.count
  end

  test "an unknown profile, or a body sent as text, is refused, and nothing is kept" do
    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "everything", body: gzipped(capture_body) } }
    assert_response :unprocessable_content

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "power_run", body: "not a file" } }
    assert_response :unprocessable_content

    assert_equal 0, Capture.count
  end

  test "a body whose lines are not a session note with a whole session and record count is refused, and nothing is kept" do
    [ ActiveSupport::Gzip.compress("42\n"), ActiveSupport::Gzip.compress(%("session"\n)),
      capture_body(session: nil), capture_body(records: "960"), capture_body(session: 2**64) ].each do |body|
      post briefing_device_captures_path(device_slug: "go-00012a"),
        params: { capture: { profile: "power_run", body: gzipped(body) } }

      assert_response :unprocessable_content
    end
    assert_equal 0, Capture.count
  end

  test "a screen test whose inflated body runs past the ceiling is refused, and nothing is kept" do
    header = [
      { type: "session", log: "diagnostics", session: 1785628800, records: 3000, closed: true, truncated: false },
      { log: "diagnostics", session: 1785628800, type: "boot", firmware_major: 0, firmware_minor: 4, firmware_revision: 1,
        firmware_build: 1702, profile: "screen" }
    ].map { "#{it.to_json}\n" }.join
    bomb = ActiveSupport::Gzip.compress(header + ("{}\n" * 2_100))

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", body: gzipped(bomb) } }

    assert_response :unprocessable_content
    assert_equal 0, Capture.count
  end

  test "uploads from the same IPv6 /56 network share the ten-an-hour limit, while another network stays open" do
    10.times do |i|
      post briefing_device_captures_path(device_slug: "go-00012a"),
        params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785628800 + i)) } },
        headers: { "REMOTE_ADDR" => "2001:db8:1:#{i + 1}::1" }
      assert_response :created
    end

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785628900)) } },
      headers: { "REMOTE_ADDR" => "2001:db8:1:ff::9" }
    assert_response :too_many_requests
    assert_equal "3600", response.headers["Retry-After"]
    assert_equal 10, Capture.count

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785628901)) } },
      headers: { "REMOTE_ADDR" => "2001:db8:1:100::1" }
    assert_response :created
    assert_equal 11, Capture.count
  end

  test "one network is capped at fifteen uploads a day, so it cannot fill the site-wide daily cap for other pilots" do
    10.times do |i|
      post briefing_device_captures_path(device_slug: "go-00012a"),
        params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785629000 + i)) } },
        headers: { "REMOTE_ADDR" => "2001:db8:2:#{i + 1}::1" }
      assert_response :created
    end

    travel 61.minutes do
      5.times do |i|
        post briefing_device_captures_path(device_slug: "go-00012a"),
          params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785629100 + i)) } },
          headers: { "REMOTE_ADDR" => "2001:db8:2:#{i + 11}::1" }
        assert_response :created
      end

      post briefing_device_captures_path(device_slug: "go-00012a"),
        params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785629200)) } },
        headers: { "REMOTE_ADDR" => "2001:db8:2:ff::1" }
      assert_response :too_many_requests
      assert_equal "86400", response.headers["Retry-After"]
      assert_equal 15, Capture.count

      post briefing_device_captures_path(device_slug: "go-00012a"),
        params: { capture: { profile: "power_run", body: gzipped(capture_body(session: 1785629201)) } },
        headers: { "REMOTE_ADDR" => "2001:db8:3:1::1" }
      assert_response :created
      assert_equal 16, Capture.count
    end
  end

  test "once the daily storage cap is reached, new uploads get 429 while answers to an existing screen test still land" do
    existing = Capture.create!(device: "go-00012a", browser: "01AZ018Z", profile: "screen", body: capture_body(profile: "screen"))
    filler = Capture.create!(device: "go-00012b", profile: "full", body: capture_body(profile: "full"))
    filler.update_column :bytes, Capture::DAILY_MAX_BYTES

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "power_run", body: gzipped(capture_body) } },
      headers: { "REMOTE_ADDR" => "203.0.113.10" }
    assert_response :too_many_requests
    assert response.headers["Retry-After"].to_i.positive?
    assert_equal 2, Capture.count

    post briefing_device_captures_path(device_slug: "go-00012a"),
      params: { capture: { profile: "screen", scores: { stock: "black" }, body: gzipped(capture_body(profile: "screen")) } },
      headers: { "X-Briefing-Browser" => "01AZ018Z", "REMOTE_ADDR" => "203.0.113.11" }
    assert_response :ok
    assert_equal({ "stock" => "black" }, existing.reload.scores)
  end

  private
    def gzipped(bytes) = Rack::Test::UploadedFile.new(StringIO.new(bytes), "application/gzip", original_filename: "capture.ndjson.gz")
end
