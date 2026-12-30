require "test_helper"

class Briefing::Skypost::NotTrackedsControllerTest < ActionDispatch::IntegrationTest
  SAMPLE_CSV = <<~CSV
    #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
    'I','3C6586','Cessna 172','D-EABC','','N','Y'
  CSV

  test "rate limits not_tracked downloads to 60 a minute with Retry-After" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      with_config(skypost_not_tracked_list: path) do
        list = Skypost::NotTrackedList.build(SAMPLE_CSV)
        Skypost::NotTrackedList.store(list.binary)

        60.times do
          get briefing_skypost_not_tracked_path
          assert_response :success
        end

        get briefing_skypost_not_tracked_path

        assert_response :too_many_requests
        assert_equal "60", response.headers["Retry-After"]
      end
    end
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      with_config(skypost_not_tracked_list: path) do
        list = Skypost::NotTrackedList.build(SAMPLE_CSV)
        Skypost::NotTrackedList.store(list.binary)

        60.times do |index|
          get briefing_skypost_not_tracked_path,
            env: { "REMOTE_ADDR" => "2001:db8:3:#{index.to_s(16)}::1" }
          assert_response :success
        end

        get briefing_skypost_not_tracked_path,
          env: { "REMOTE_ADDR" => "2001:db8:3:ff::9" }

        assert_response :too_many_requests
        assert_equal "60", response.headers["Retry-After"]

        get briefing_skypost_not_tracked_path,
          env: { "REMOTE_ADDR" => "2001:db8:3:100::1" }
        assert_response :success
      end
    end
  end

  test "a publicly cached not_tracked answer sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      with_config(skypost_not_tracked_list: path) do
        list = Skypost::NotTrackedList.build(SAMPLE_CSV)
        Skypost::NotTrackedList.store(list.binary)

        get briefing_skypost_not_tracked_path,
          headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }
      end
    end

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end
end
