require "test_helper"

class Skypost::MetarTest < ActiveSupport::TestCase
  KEY = OpenSSL::PKey::EC.generate("prime256v1")
  CERTIFICATE = OpenSSL::X509::Certificate.new.tap do |certificate|
    certificate.version = 2
    certificate.serial = 2
    certificate.subject = certificate.issuer = OpenSSL::X509::Name.parse("/CN=skypost-metar-test")
    certificate.public_key = KEY
    certificate.not_before = 1.minute.ago
    certificate.not_after = 1.day.from_now
    certificate.add_extension(OpenSSL::X509::ExtensionFactory.new.create_extension("subjectAltName", "IP:127.0.0.1"))
    certificate.sign(KEY, "SHA256")
  end
  OpenSSL::SSL::SSLContext::DEFAULT_CERT_STORE.add_cert(CERTIFICATE)

  test "finds Bordeaux-Merignac first for coordinates near Bordeaux" do
    nearest = Skypost::Metar.nearest(latitude: 44.8283, longitude: -0.7156)

    assert_equal "LFBD", nearest.first.first.icao
    assert_operator nearest.first.last, :<, 5.0
  end

  test "parses the latest METAR per ICAO and resolves month boundaries" do
    feed = <<~TXT
      AUTO LFBD 312330Z 07004KT 9999 OVC005 07/07 Q1033=
      AUTO LFBD 010000Z 06006KT 9999 OVC005 07/07 Q1034=
      LFBC 010000Z 08005KT 9999 BKN006 06/06 Q9999=
    TXT

    parsed = Skypost::Metar.parse_feed(feed, now: Time.utc(2027, 1, 1, 0, 20, 0))

    assert_equal [ "LFBD" ], parsed.keys
    assert_equal 1034, parsed["LFBD"][:qnh_hpa]
    assert_equal Time.utc(2027, 1, 1, 0, 0, 0).to_i, parsed["LFBD"][:observed_utc_s]
  end

  test "for_position returns the closest station with a fresh QNH and caches it" do
    cache = ActiveSupport::Cache::MemoryStore.new
    now = Time.utc(2026, 12, 26, 0, 30, 0)

    report = vcr("met_no/bordeaux") do
      Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, now:, cache:)
    end

    assert_equal "LFBD", report.icao
    assert_equal 2, report.distance_km
    assert_equal 1034, report.qnh_hpa
    assert_equal Time.utc(2026, 12, 26, 0, 0, 0), report.observed_at

    cached = Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, now:, cache:)
    assert_equal report, cached
  end

  test "for_position skips a stale nearest airfield and falls back to the next nearest active station" do
    cache = ActiveSupport::Cache::MemoryStore.new
    now = Time.utc(2026, 12, 26, 0, 30, 0)

    report = vcr("met_no/bordeaux_fallback") do
      Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, now:, cache:)
    end

    assert_equal "LFBC", report.icao
    assert_equal 1033, report.qnh_hpa
  end

  test "for_position returns nil far outside Europe without hitting the network" do
    assert_nil Skypost::Metar.for_position(latitude: 0.0, longitude: 0.0)
  end

  test "a slow METAR upstream that holds its answer open is cut at the deadline" do
    cache = ActiveSupport::Cache::MemoryStore.new

    stub_const(Skypost::Metar, :DEADLINE, 0.2) do
      stub_const(Skypost::Metar, :ALLOWED_HOSTS, %w[127.0.0.1]) do
        holding_server("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1000\r\n\r\nAUTO ") do |url|
          stub_const(Skypost::Metar, :SOURCE_BASE, url) do
            error = assert_raises(Skypost::Metar::Unavailable) do
              Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, cache:)
            end
            assert_match(/within 0.2 seconds/, error.message)
          end
        end
      end
    end
  end

  private
    def holding_server(answer)
      context = OpenSSL::SSL::SSLContext.new.tap { |context| context.key, context.cert = KEY, CERTIFICATE }
      server = OpenSSL::SSL::SSLServer.new(TCPServer.new("127.0.0.1", 0), context)
      peer = Thread.new do
        loop do
          socket = server.accept
          socket.gets("\r\n\r\n")
          socket.write(answer)
          socket.to_io.wait_readable
          socket.close
        end
      end

      yield "https://127.0.0.1:#{server.to_io.local_address.ip_port}/metar.txt"
    ensure
      peer&.kill
      server&.close
    end
end
