require "test_helper"

class Briefing::SkypostTest < ActionDispatch::IntegrationTest
  DISCLAIMER = "skyPost is a ground station for an airfield. It is not a skyBlip and does not go in an aircraft."

  SAMPLE_CSV = <<~CSV
    #DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED
    'I','3C6586','Cessna 172','D-EABC','','N','Y'
    'F','3DD123','ASK-21','F-CABC','CD','N','Y'
  CSV

  test "every skyPost page uses the skyPost wordmark, opens on the disclaimer, and has no inline styles or scripts" do
    %w[/briefing/skypost /briefing/skypost/install /briefing/skypost/stations/post-00012a].each do |path|
      vcr("github/releases") { get path }

      assert_response :success, path
      assert_select "header.app-bar .wordmark[aria-label='skyPost']", 1, path
      assert_select "header.app-bar .wordmark[aria-label='skyBlip']", 0, path
      assert_select "meta[name=robots][content='noindex, nofollow']", 1, path
      assert_select "main .unit-message", text: DISCLAIMER
      assert_select "nav.fleet", 0, path
      assert_select "main script, main style, main [style], main [onclick]", 0, path
    end
  end

  test "the stations index offers Bluetooth and USB connection buttons alongside station installation" do
    get briefing_skypost_root_path

    assert_response :success
    assert_select "[data-controller='skypost-station'][data-skypost-station-install-path-value='/briefing/skypost/install']"
    assert_select "button[data-action='skypost-station#connectBle']", text: "Connect over Bluetooth"
    assert_select "button[data-action='skypost-station#connectUsb']", text: "Connect over USB"
    assert_select "a[href='/briefing/skypost/install']", text: "Install a station"
  end

  test "the station page shows state, settings, relay modes, feed sources, firmware status, not-tracked list date, and OGN ODbL attribution" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-not-tracked.bin")
      with_config(skypost_not_tracked_list: path) do
        list = Skypost::NotTrackedList.build(SAMPLE_CSV, generated_at: Time.utc(2026, 12, 25, 3, 15, 0))
        Skypost::NotTrackedList.store(list.binary)
        station = Unit.create!(device_id: "9999999999999999", product: "skypost", variant: "deck", serial: 0x012a, activated_at: Time.current)
        station.record_firmware(version: "0.9.0+4000", release: true, source: "attested")

        get briefing_skypost_station_path(slug: "post-00012a")

        assert_response :success
        assert_select "h1", text: "skyPost Deck 00012A"
        assert_select "dd", text: "00012A"
        assert_select "dd", text: "Activated"
        assert_select "dd", text: "0.9.0+4000"
        assert_select "dd", text: /2026-12-25 03:15 UTC/
        assert_select "form.unit-settings[method=post]"
        assert_select "form.unit-settings fieldset[disabled]"
        assert_select "form.unit-settings button[type=submit]", 0
        assert_select "[data-controller='skypost-station'][data-skypost-station-manifest-value='/briefing/skypost/manifest']"
        assert_select "button[data-action='skypost-station#connectBle']", text: "Connect over Bluetooth"
        assert_select "button[data-action='skypost-station#connectUsb']", text: "Connect over USB"
        assert_select "button[data-action='skypost-station#activate']", text: "Activate station"
        assert_select "button[data-action='skypost-station#installLatest'][hidden]"
        assert_select "button[data-action='skypost-station#chooseFirmware']", text: "Update firmware (.bin)"
        assert_select "input[name=station_name][maxlength='23']"
        assert_select "input[name=wifi_ssid]"
        assert_select "input[name=wifi_password][type=password]"
        assert_select "select[name=relay_mode] option[value=normal]", text: /Normal \(30 km\)/
        assert_select "select[name=relay_mode] option[value=wide]", text: /Wide \(100 km, test\)/
        assert_select "select[name=feed_source] option[value=ogn]", text: /OGN/
        assert_select "select[name=feed_source] option[value=adsbfi]", text: /adsb\.fi/
        assert_select "select[name=feed_source] option[value=both]", text: /OGN and adsb\.fi/
        assert_select "a[href='https://www.glidernet.org']", text: /Open Glider Network/
        assert_select "a[href='https://opendatacommons.org/licenses/odbl/']", text: /ODbL/
      end
    end
  end

  test "setup links to the T-Beam installer before and during drive selection" do
    get briefing_setup_path

    assert_response :success
    %w[start drive].each do |panel|
      assert_select "section[data-panel=#{panel}] a[href=?]", briefing_skypost_install_path, text: /T-Beam Supreme/
    end
  end

  test "the install page explains WebSerial ESP32-S3 0x303A install and activation and warns when a skyBlip Go is plugged in" do
    vcr("github/unavailable") { get briefing_skypost_install_path }

    assert_select "button[data-action='skypost-install#latest']", 0
    assert_select "button[data-action='skypost-install#local']"
    assert_select "input[type='file'][accept='.bin']"
    assert_select "progress[max='100']"
    assert_select "details[open]", text: /Hold BOOT, tap RESET, release BOOT/
    assert_select "button[data-action='skypost-station#connectUsb']"

    assert_response :success
    assert_select "main", text: /WebSerial/
    assert_select "main", text: /ESP32-S3/
    assert_select "code", text: "0x303A"
    assert_select "main", text: /skyBlip Go/
    assert_select "main a[href='/briefing/setup']"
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

  test "the manifest endpoint returns latest per signing key with size and sha256, never offering dev to production" do
    prod_sha = "a" * 64
    dev_sha = "b" * 64
    branch_sha = "c" * 64
    releases_json = [
      {
        "tag_name" => "dev-4002-feat-x",
        "name" => "skyBlip dev 0.9.1+4002",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-27T00:00:00Z",
        "body" => "",
        "assets" => [
          { "name" => "skypost-deck-dev-4002-feat-x.signed.bin", "size" => 512000, "digest" => "sha256:#{branch_sha}" }
        ]
      },
      {
        "tag_name" => "dev-4001",
        "name" => "skyBlip dev 0.9.1+4001",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-26T00:00:00Z",
        "body" => "",
        "assets" => [
          { "name" => "skypost-deck-dev-4001.signed.bin", "size" => 510000, "digest" => "sha256:#{dev_sha}" }
        ]
      },
      {
        "tag_name" => "v0.9.0",
        "name" => "skyBlip 0.9.0+4000",
        "prerelease" => false,
        "draft" => false,
        "created_at" => "2026-12-25T00:00:00Z",
        "body" => "",
        "assets" => [
          { "name" => "skyblip-go-0.9.0.signed.bin", "size" => 400000, "digest" => "sha256:#{"0" * 64}" },
          { "name" => "skypost-deck-0.9.0.factory.bin", "size" => 650000, "digest" => "sha256:#{"1" * 64}" },
          { "name" => "skypost-deck-0.9.0.signed.bin", "size" => 500000, "digest" => "sha256:#{prod_sha}" }
        ]
      }
    ].to_json

    stub_request(:get, Release::API_URL).to_return(status: 200, body: releases_json)

    get briefing_skypost_manifest_path(format: :json)

    assert_response :success
    body = response.parsed_body
    assert_equal "skypost", body["product"]
    assert_equal "release", body.dig("latest", "production", "track")
    assert_equal Release::KEYS.fetch("production"), body.dig("latest", "production", "key")
    assert_equal "skypost-deck-0.9.0.signed.bin", body.dig("latest", "production", "file")
    assert_equal 500000, body.dig("latest", "production", "size")
    assert_equal prod_sha, body.dig("latest", "production", "sha256")
    assert_equal "http://www.example.com/releases/v0.9.0/skypost-deck-0.9.0.signed.bin", body.dig("latest", "production", "url")

    assert_equal "development", body.dig("latest", "development", "track")
    assert_equal Release::KEYS.fetch("development"), body.dig("latest", "development", "key")
    assert_equal "dev-4001", body.dig("latest", "development", "tag")
    assert_equal 510000, body.dig("latest", "development", "size")
    assert_equal dev_sha, body.dig("latest", "development", "sha256")
    assert_equal 3, body["releases"].size
    production = body.dig("latest", "production")
    assert_equal "skypost-deck-0.9.0.factory.bin", production["factory_file"]
    assert_equal 650000, production["factory_size"]
    assert_equal "1" * 64, production["factory_sha256"]
    assert_equal "http://www.example.com/releases/v0.9.0/skypost-deck-0.9.0.factory.bin", production["factory_url"]
    assert_not body.dig("latest", "development").key?("factory_file")

    get briefing_skypost_install_path
    assert_response :success
    assert_select "button[data-action='skypost-install#latest']", text: "Flash T-Beam Supreme over USB"
    assert_select "[data-skypost-install-url-value='/releases/v0.9.0/skypost-deck-0.9.0.factory.bin']"
  end

  test "the install page prefers stable factory images over newer beta, main dev, and branch builds" do
    releases_json = [
      {
        "tag_name" => "dev-4003-feat-x",
        "name" => "skyBlip dev 0.9.1+4003",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-28T00:00:00Z",
        "body" => "",
        "assets" => [ { "name" => "skypost-deck-dev-4003-feat-x.factory.bin", "size" => 650000 } ]
      },
      {
        "tag_name" => "v0.9.1-beta.1",
        "name" => "skyBlip 0.9.1-beta.1",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-27T00:00:00Z",
        "body" => "",
        "assets" => [ { "name" => "skypost-deck-0.9.1-beta.1.factory.bin", "size" => 650000 } ]
      },
      {
        "tag_name" => "dev-4001",
        "name" => "skyBlip dev 0.9.1+4001",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-26T00:00:00Z",
        "body" => "",
        "assets" => [ { "name" => "skypost-deck-dev-4001.factory.bin", "size" => 650000 } ]
      },
      {
        "tag_name" => "v0.9.0",
        "name" => "skyBlip 0.9.0+4000",
        "prerelease" => false,
        "draft" => false,
        "created_at" => "2026-12-25T00:00:00Z",
        "body" => "",
        "assets" => [ { "name" => "skypost-deck-0.9.0.factory.bin", "size" => 650000 } ]
      }
    ].to_json

    stub_request(:get, Release::API_URL).to_return(status: 200, body: releases_json)

    get briefing_skypost_install_path
    assert_response :success
    assert_select "[data-skypost-install-url-value='/releases/v0.9.0/skypost-deck-0.9.0.factory.bin']"
  end

  test "the install page falls back to the newest main dev factory image and ignores branch builds" do
    releases_json = [
      {
        "tag_name" => "dev-4003-feat-x",
        "name" => "skyBlip dev 0.9.1+4003",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-28T00:00:00Z",
        "body" => "",
        "assets" => [ { "name" => "skypost-deck-dev-4003-feat-x.factory.bin", "size" => 650000 } ]
      },
      {
        "tag_name" => "dev-4001",
        "name" => "skyBlip dev 0.9.1+4001",
        "prerelease" => true,
        "draft" => false,
        "created_at" => "2026-12-26T00:00:00Z",
        "body" => "",
        "assets" => [ { "name" => "skypost-deck-dev-4001.factory.bin", "size" => 650000 } ]
      }
    ].to_json

    stub_request(:get, Release::API_URL).to_return(status: 200, body: releases_json)

    get briefing_skypost_install_path
    assert_response :success
    assert_select "[data-skypost-install-url-value='/releases/dev-4001/skypost-deck-dev-4001.factory.bin']"
  end

  test "station routes reject Go and Bravo slugs, and Briefing device routes reject post slugs" do
    get "/briefing/skypost/stations/go-00012a"
    assert_response :not_found

    get "/briefing/devices/post-00012a"
    assert_response :not_found
  end

  test "skyPost is linked quietly from Tools and roadmap, and stays absent from Briefing home, menu, fleet, sitemap, and llms.txt" do
    get briefing_tools_path
    assert_response :success
    assert_select "ul.tools-list li:last-child a[href='/briefing/skypost']", text: /skyPost ground stations/

    get "/roadmap"
    assert_response :success
    assert_select "a[href='/briefing/skypost']"

    get briefing_root_path
    assert_response :success
    assert_select "header.app-bar a[href*='skypost']", 0
    assert_select "a[href*='skypost']", 0
    assert_select "nav.fleet", text: /\A(?!.*skyPost).*\z/m

    sitemap_xml = Content::Sitemap.new.to_xml
    assert_not_includes sitemap_xml, "/briefing/skypost"

    get "/llms.txt"
    assert_response :success
    assert_not_includes response.body, "/briefing/skypost"

    assert_match Event::Journal::DEVICE, "post-00012a"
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
end
