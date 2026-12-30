require "test_helper"

class Briefing::SkypostTest < ActionDispatch::IntegrationTest
  MENU = [ "Your devices", "Add a device", "Settings", "Developer tools", "Install the app", "skyblip.eu" ].freeze

  SAMPLE_CSV = <<~CSV
    #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
    'I','3C6586','Cessna 172','D-EABC','','N','Y'
    'F','3DD123','ASK-21','F-CABC','CD','N','Y'
  CSV

  test "the skyPost pages of old lead for good into the unified Briefing" do
    {
      "/briefing/skypost" => "/briefing",
      "/briefing/skypost/install" => "/briefing/setup?product=skypost",
      "/briefing/skypost/install?installed=skypost&tag=0A44&build=0.9.0%2B4000" => "/briefing/setup?build=0.9.0%2B4000&installed=skypost&product=skypost&tag=0a44",
      "/briefing/skypost/install?intent=activate" => "/briefing/setup?intent=activate&product=skypost",
      "/briefing/skypost/install?intent=erase&next=https://example.com" => "/briefing/setup?product=skypost",
      "/briefing/skypost/stations/post-00012a" => "/briefing/devices/post-00012a"
    }.each do |from, to|
      get from

      assert_response :moved_permanently, from
      assert_redirected_to to, from
    end
  end

  test "a station's page renders in the Briefing shell, with the station's sections and none of an aircraft's" do
    get briefing_device_path(slug: "post-00012a")

    assert_response :success
    assert_select "header.app-bar .wordmark[aria-label='skyBlip']", 1
    assert_select "h1", text: "skyPost Deck 00012A"
    assert_select "nav.fleet", 1
    assert_select "[data-controller~=station]", 1
    assert_select "[data-controller~=aircraft], [data-controller~=tango], [name=callsign]", 0
    assert_select "input[type=password][data-station-passphrase]:not([name]):not([value])", 1
    assert_select "select[name=relay_mode] option", 2
    assert_select "select[name=feed_source] option", 3
    assert_select "a[href='https://www.glidernet.org']", text: "Open Glider Network"
    assert_select "a[href='https://opendatacommons.org/licenses/odbl/']", text: "ODbL"
    assert_select "main script, main style, main [style], main [onclick]", 0

    get briefing_device_path(slug: "go-00012a")
    assert_select "[data-controller~=station], [data-station-passphrase]", 0
    assert_select "[data-controller~=aircraft]"
  end

  test "a station answers the pages it supports and no other" do
    { "firmware" => :success, "diagnostics" => :success, "browsers" => :success, "terminal" => :success, "handoff" => :success,
      "firmware/channel" => :redirect, "screen_test" => :not_found }.each do |page, status|
      get "/briefing/devices/post-00012a/#{page}"
      assert_response status, page
    end

    %w[/briefing/devices/bravo-3f2a/screen_test /briefing/skypost/stations/go-00012a].each do |path|
      get path
      assert_response :not_found, path
    end
    post "/briefing/devices/post-00012a/captures"
    assert_response :not_found
  end

  test "every page has the one menu, and Tools no longer detours to skyPost" do
    %w[/briefing /briefing/setup /briefing/activate /briefing/preferences /briefing/tools /briefing/devices/post-00012a].each do |path|
      get path

      assert_response :success, path
      assert_select "meta[name=robots][content='noindex, nofollow']", 1, path
      assert_equal MENU, css_select("header.app-bar .app-menu li").map { it.text.strip }, path
      assert_select "a[href*='/briefing/skypost']", 0, path
    end
  end

  test "Home pictures the three products, and each card only hints Setup" do
    get briefing_root_path

    assert_equal %w[go bravo skypost].map { "/briefing/setup?product=#{it}" }, css_select(".product-card a").map { it["href"] }
    assert_select ".product-card img", 3
  end

  test "search engines and llms.txt do not list the skyPost addresses" do
    assert_not_includes Content::Sitemap.new.to_xml, "/briefing/skypost"

    get "/llms.txt"
    assert_not_includes response.body, "/briefing/skypost"
    assert_match Event::Journal::DEVICE, "post-00012a"
  end

  test "the not_tracked endpoint returns 503 when no list exists yet, and signed SKPN binary with Cache-Control once built" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      with_config(skypost_not_tracked_list: path) do
        get briefing_skypost_not_tracked_path

        assert_response :service_unavailable

        list = Skypost::NotTrackedList.build(SAMPLE_CSV, generated_at: Time.utc(2026, 12, 25, 3, 15, 0))
        Skypost::NotTrackedList.store(list.binary)

        get briefing_skypost_not_tracked_path

        assert_response :success
        assert_equal "application/octet-stream", response.media_type
        assert_includes response.headers["Cache-Control"], "max-age=3600"
        assert_equal list.binary, response.body.b
        assert Skypost::NotTrackedList.from_binary(response.body.b).verified_by?(Identity::ServerKey.current.public_key)
      end
    end
  end

  test "the metar endpoint returns the closest European station QNH, validates coordinates, and handles upstream failure" do
    get briefing_skypost_metar_path(format: :json)
    assert_response :bad_request

    get briefing_skypost_metar_path(lat: "999", lon: "0", format: :json)
    assert_response :bad_request

    get briefing_skypost_metar_path(lat: "0", lon: "0", format: :json)
    assert_response :not_found

    travel_to Time.utc(2026, 12, 26, 0, 30, 0) do
      Rails.cache.clear
      vcr("met_no/bordeaux") do
        get briefing_skypost_metar_path(lat: "44.8283", lon: "-0.7156", format: :json)
      end

      assert_response :success
      assert_includes response.headers["Cache-Control"], "max-age=600"
      body = response.parsed_body
      assert_equal "LFBD", body["icao"]
      assert_equal 2, body["distance_km"]
      assert_equal 1034, body["qnh_hpa"]
      assert_equal Time.utc(2026, 12, 26, 0, 0, 0).to_i, body["observed_utc_s"]

      Rails.cache.clear
      vcr("met_no/unavailable") do
        get briefing_skypost_metar_path(lat: "44.8283", lon: "-0.7156", format: :json)
      end
      assert_response :service_unavailable
    end
  end

  test "the callsigns endpoint returns identified OGN callsigns, omits opted-out IDs, and validates input" do
    get briefing_skypost_callsigns_path(format: :json)
    assert_response :bad_request

    get briefing_skypost_callsigns_path(ids: "not-hex", format: :json)
    assert_response :bad_request

    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_identity_directory: path) do
        get briefing_skypost_callsigns_path(ids: "063DD123", format: :json)
        assert_response :service_unavailable

        csv = <<~CSV
          #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
          'F','3DD123','ASK-21','F-CABC','CD','Y','Y'
          'O','AABBCC','LS-8','D-1234','AB','Y','N'
          'I','3C6586','Cessna 172','D-EABC','','N','Y'
        CSV
        directory = Skypost::IdentityDirectory.build(Skypost::OgnDatabase.parse_all(csv).fetch(:identities))
        Skypost::IdentityDirectory.store(directory.binary)

        get briefing_skypost_callsigns_path(ids: "063DD123,07AABBCC,053C6586", format: :json)
        assert_response :success
        assert_includes response.headers["Cache-Control"], "max-age=3600"
        assert_equal({ "063DD123" => "F-CABC" }, response.parsed_body)
      end
    end
  end

  test "missing not_tracked or callsigns files enqueue one refresh job per cooldown window" do
    Dir.mktmpdir do |dir|
      not_tracked_path = File.join(dir, "skypost-not-tracked.bin")
      identities_path = File.join(dir, "skypost-identities.bin")
      with_memory_cache do
        with_config(skypost_not_tracked_list: not_tracked_path, skypost_identity_directory: identities_path) do
          assert_enqueued_jobs 1, only: Skypost::RefreshNotTrackedListJob do
            get briefing_skypost_not_tracked_path
            assert_response :service_unavailable

            get briefing_skypost_not_tracked_path
            assert_response :service_unavailable

            get briefing_skypost_callsigns_path(ids: "063DD123", format: :json)
            assert_response :service_unavailable
          end

          travel Skypost::RefreshNotTrackedListJob::ENQUEUE_COOLDOWN + 1.second do
            assert_enqueued_jobs 1, only: Skypost::RefreshNotTrackedListJob do
              get briefing_skypost_callsigns_path(ids: "063DD123", format: :json)
              assert_response :service_unavailable
            end
          end

          stub_request(:get, Skypost::NotTrackedList::SOURCE_URL).to_return(status: 200, body: SAMPLE_CSV)
          Skypost::RefreshNotTrackedListJob.perform_now

          assert_no_enqueued_jobs only: Skypost::RefreshNotTrackedListJob do
            get briefing_skypost_not_tracked_path
            assert_response :success

            get briefing_skypost_callsigns_path(ids: "063DD123", format: :json)
            assert_response :success
          end
        end
      end
    end
  end
end
