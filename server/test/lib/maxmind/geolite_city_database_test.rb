require "test_helper"
require_relative "../../test_helpers/geoip2_database_helper"
require_relative "../../test_helpers/log_capture_helper"

class Maxmind::GeoliteCityDatabaseTest < ActiveSupport::TestCase
  include Geoip2DatabaseHelper, LogCaptureHelper

  test "a database as recent as the one MaxMind publishes is not downloaded again" do
    output = capture_log do
      VCR.use_cassette("maxmind/geolite_city_last_modified") { Maxmind::GeoliteCityDatabase.update_now }
    end

    assert_not_requested :get, %r{https?://}
    assert_match(/\[MaxMind\] Database is up to date/, output)
  end

  test "a database older than the one MaxMind publishes is replaced by the download its checksum vouches for" do
    FileUtils.touch(@geoip2_database_path, mtime: MAXMIND_PUBLISHED_AT - 1.day)

    output = capture_log do
      VCR.use_cassette("maxmind/geolite_city_download") { Maxmind::GeoliteCityDatabase.update_now }
    end

    assert_equal RecordedGeoliteArchive::BUILD_EPOCH, MaxMindDB.new(@geoip2_database_path.to_s).metadata.fetch("build_epoch")
    assert_operator File.mtime(@geoip2_database_path), :>, MAXMIND_PUBLISHED_AT - 1.day
    assert_match(/\[MaxMind\] Database updated/, output)
  end

  test "the credentials go to MaxMind and never to the storage host it redirects a download to" do
    FileUtils.touch(@geoip2_database_path, mtime: MAXMIND_PUBLISHED_AT - 1.day)

    capture_log do
      VCR.use_cassette("maxmind/geolite_city_download") { Maxmind::GeoliteCityDatabase.update_now }
    end

    assert_requested(:head, %r{\Ahttps://download\.maxmind\.com/}, times: 1) { it.headers["Authorization"]&.start_with?("Basic ") }
    assert_requested(:get, %r{\Ahttps://download\.maxmind\.com/}, times: 2) { it.headers["Authorization"]&.start_with?("Basic ") }
    assert_requested(:get, %r{\.r2\.cloudflarestorage\.com/}, times: 2) { !it.headers.key?("Authorization") }
  end

  test "redirects to non-https, disallowed hosts, or URLs with userinfo are refused" do
    FileUtils.touch(@geoip2_database_path, mtime: MAXMIND_PUBLISHED_AT - 1.day)

    [
      "http://mm-prod-geoip-databases.example.r2.cloudflarestorage.com/builds/db.tar.gz",
      "https://169.254.169.254/latest/meta-data/",
      "https://attacker.example/builds/db.tar.gz",
      "https://user:pass@mm-prod-geoip-databases.example.r2.cloudflarestorage.com/builds/db.tar.gz"
    ].each do |location|
      WebMock.reset!
      stub_request(:head, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
        .to_return(status: 200, headers: { "Last-Modified" => MAXMIND_PUBLISHED_AT.httpdate })
      stub_request(:get, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
        .to_return(status: 302, headers: { "Location" => location })

      VCR.turned_off do
        assert_raises(Maxmind::DownloadError, location) { Maxmind::GeoliteCityDatabase.update_now }
      end
    end
  end

  test "an oversized checksum response is refused before reading further" do
    FileUtils.touch(@geoip2_database_path, mtime: MAXMIND_PUBLISHED_AT - 1.day)
    stub_request(:head, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
      .to_return(status: 200, headers: { "Last-Modified" => MAXMIND_PUBLISHED_AT.httpdate })
    stub_request(:get, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
      .to_return(status: 200, body: "archive")
    stub_request(:get, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz.sha256")
      .to_return(status: 200, body: "a" * (Maxmind::GeoliteCityDatabase::MAX_CHECKSUM_BYTES + 1))

    VCR.turned_off do
      assert_raises(Maxmind::DownloadError) { Maxmind::GeoliteCityDatabase.update_now }
    end
  end

  test "lookup reloads the cached reader after the database file is replaced on disk" do
    MaxmindDatabaseFile.write(@geoip2_database_path, build_epoch: BUILD_EPOCH,
      place: { "country" => { "names" => { "en" => "France" } } })
    FileUtils.touch(@geoip2_database_path, mtime: MAXMIND_PUBLISHED_AT - 1.hour)

    assert_equal "France", Maxmind::GeoliteCityDatabase.lookup("203.0.113.1").country.name

    replacement = @geoip2_database_path.dirname.join("GeoLite2-City.new.mmdb")
    MaxmindDatabaseFile.write(replacement, build_epoch: BUILD_EPOCH + 1,
      place: { "country" => { "names" => { "en" => "Germany" } } })
    FileUtils.touch(replacement, mtime: MAXMIND_PUBLISHED_AT)
    File.rename(replacement, @geoip2_database_path)

    assert_equal "Germany", Maxmind::GeoliteCityDatabase.lookup("203.0.113.1").country.name
  end

  test "too many redirects or a redirect without a location is refused" do
    FileUtils.touch(@geoip2_database_path, mtime: MAXMIND_PUBLISHED_AT - 1.day)
    stub_request(:head, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
      .to_return(status: 200, headers: { "Last-Modified" => MAXMIND_PUBLISHED_AT.httpdate })
    stub_request(:get, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
      .to_return(status: 302, headers: { "Location" => "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz" })

    VCR.turned_off do
      assert_raises(Maxmind::DownloadError) { Maxmind::GeoliteCityDatabase.update_now }
    end

    WebMock.reset!
    stub_request(:head, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
      .to_return(status: 200, headers: { "Last-Modified" => MAXMIND_PUBLISHED_AT.httpdate })
    stub_request(:get, "https://download.maxmind.com/geoip/databases/GeoLite2-City/download?suffix=tar.gz")
      .to_return(status: 302)

    VCR.turned_off do
      assert_raises(Maxmind::DownloadError) { Maxmind::GeoliteCityDatabase.update_now }
    end
  end
end
