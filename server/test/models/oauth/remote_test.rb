require "test_helper"

class OAuth::RemoteTest < ActiveSupport::TestCase
  KEY = OpenSSL::PKey::EC.generate("prime256v1")
  CERTIFICATE = OpenSSL::X509::Certificate.new.tap do |certificate|
    certificate.version = 2
    certificate.serial = 1
    certificate.subject = certificate.issuer = OpenSSL::X509::Name.parse("/CN=127.0.0.1")
    certificate.public_key = KEY
    certificate.not_before = 1.minute.ago
    certificate.not_after = 1.day.from_now
    certificate.add_extension(OpenSSL::X509::ExtensionFactory.new.create_extension("subjectAltName", "IP:127.0.0.1"))
    certificate.sign(KEY, "SHA256")
  end
  OpenSSL::SSL::SSLContext::DEFAULT_CERT_STORE.add_cert(CERTIFICATE)

  test "private, loopback, link-local, CGNAT and reserved addresses are refused" do
    [ "127.0.0.1", "10.0.0.1", "100.64.0.1", "169.254.169.254", "172.16.0.1", "192.168.1.1", "0.0.0.0", "224.0.0.1",
      "[::1]", "[fd00::1]", "[fe80::1]", "[::ffff:127.0.0.1]", "[::ffff:169.254.169.254]" ].each do |host|
      error = assert_raises(OAuth::Remote::Unreadable, host) { OAuth::Remote.fetch(URI("https://#{host}/client.json")) }
      assert_match(/private address/, error.message)
    end
  end

  test "a host resolving to a private address, even alongside a public one, is refused" do
    [ %w[127.0.0.1], %w[93.184.216.34 10.0.0.1], %w[::ffff:169.254.169.254] ].each do |addresses|
      with_resolution(addresses) do
        error = assert_raises(OAuth::Remote::Unreadable, addresses.inspect) do
          OAuth::Remote.fetch(URI("https://agent.example/client.json"))
        end
        assert_match(/private address/, error.message)
      end
    end
  end

  test "a host that resolves to nothing is refused" do
    with_resolution([]) do
      error = assert_raises(OAuth::Remote::Unreadable) { OAuth::Remote.fetch(URI("https://missing.example/client.json")) }
      assert_match(/could not resolve/, error.message)
    end
  end

  test "a peer that closes the connection without answering is unreadable" do
    assert_unreadable ""
  end

  test "a body that claims gzip and is not is unreadable" do
    assert_unreadable "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Encoding: gzip\r\nContent-Length: 4\r\n\r\nnope"
  end

  test "a Content-Length that is no number is unreadable" do
    assert_unreadable "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: many\r\n\r\n{}"
  end

  test "a redirect, a non-JSON answer, or a body larger than 16 KB is unreadable" do
    assert_unreadable "HTTP/1.1 302 Found\r\nLocation: https://elsewhere.example/client.json\r\nContent-Length: 0\r\n\r\n"
    assert_unreadable "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: 2\r\n\r\n{}"
    oversized = %({"pad":"#{"a" * (OAuth::Remote::MAX_BYTES + 1)}"})
    assert_unreadable "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: #{oversized.bytesize}\r\n\r\n#{oversized}"
  end

  test "a peer that holds its answer open is cut at the deadline, before the timeout of each read" do
    stub_const(OAuth::Remote, :DEADLINE, 0.2) do
      answering("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 1000\r\n\r\n{", hold: true) do |uri|
        with_public_address("127.0.0.1") do
          error = assert_raises(OAuth::Remote::Unreadable) { OAuth::Remote.fetch(uri) }
          assert_match(/within 0.2 seconds/, error.message)
        end
      end
    end
  end

  test "cache expiry follows Cache-Control and Expires, clamped between five minutes and a day" do
    freeze_time do
      assert_in_delta 1.hour.from_now, fetch_headers("Cache-Control: public, max-age=3600").expires_at, 1
      assert_in_delta OAuth::Remote::MIN_CACHE.from_now, fetch_headers("Cache-Control: max-age=10").expires_at, 1
      assert_in_delta OAuth::Remote::MIN_CACHE.from_now, fetch_headers("Cache-Control: no-store").expires_at, 1
      assert_in_delta OAuth::Remote::MIN_CACHE.from_now, fetch_headers("Cache-Control: no-cache").expires_at, 1
      assert_in_delta OAuth::Remote::MAX_CACHE.from_now, fetch_headers("Cache-Control: max-age=999999").expires_at, 1
      assert_in_delta 2.hours.from_now, fetch_headers("Expires: #{2.hours.from_now.httpdate}").expires_at, 1
      assert_in_delta OAuth::Remote::MIN_CACHE.from_now, fetch_headers("Expires: #{1.hour.ago.httpdate}").expires_at, 1
      assert_in_delta OAuth::Remote::MAX_CACHE.from_now, fetch_headers("Cache-Control: public").expires_at, 1
    end
  end

  private
    def assert_unreadable(answer)
      answering(answer) do |uri|
        with_public_address("127.0.0.1") do
          assert_raises(OAuth::Remote::Unreadable) { OAuth::Remote.fetch(uri) }
        end
      end
    end

    def fetch_headers(header_line)
      body = %({"ok":true})
      answer = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n#{header_line}\r\nContent-Length: #{body.bytesize}\r\n\r\n#{body}"
      answering(answer) do |uri|
        with_public_address("127.0.0.1") { OAuth::Remote.fetch(uri) }
      end
    end

    def with_resolution(addresses)
      singleton = OAuth::Remote.singleton_class
      original = OAuth::Remote.method(:resolve)
      singleton.define_method(:resolve) { |_host| addresses }
      yield
    ensure
      singleton.define_method(:resolve, original)
    end

    def with_public_address(ipaddr)
      singleton = OAuth::Remote.singleton_class
      original = OAuth::Remote.method(:public_address)
      singleton.define_method(:public_address) { |_host| ipaddr }
      yield
    ensure
      singleton.define_method(:public_address, original)
    end

    def answering(answer, hold: false)
      context = OpenSSL::SSL::SSLContext.new.tap { |context| context.key, context.cert = KEY, CERTIFICATE }
      server = OpenSSL::SSL::SSLServer.new(TCPServer.new("127.0.0.1", 0), context)
      peer = Thread.new do
        loop do
          socket = server.accept
          socket.gets("\r\n\r\n")
          socket.write(answer)
          socket.to_io.wait_readable if hold
          socket.close
        end
      end

      yield URI("https://127.0.0.1:#{server.to_io.local_address.ip_port}/client.json")
    ensure
      peer&.kill
      server&.close
    end
end
