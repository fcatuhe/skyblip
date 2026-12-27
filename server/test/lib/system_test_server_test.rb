require "test_helper"
require "test_helpers/system_test_server"

class SystemTestServerTest < ActiveSupport::TestCase
  test "stopping waits for the request in flight" do
    entered, release = Queue.new, Queue.new
    server = SystemTestServer.new
    serving = Thread.new do
      server.run ->(_) {
        entered << true
        release.pop
        [ 200, {}, [ "served" ] ]
      }
    end
    response = Thread.new { fetch(server.port) }
    entered.pop

    stopping = Thread.new { server.stop }
    Thread.pass until stopping.stop?
    assert_predicate serving, :alive?

    release << true
    stopping.join
    serving.join
    assert_equal "served", response.value
  end

  test "the port is taken from the start and answers nobody until the server runs" do
    server = SystemTestServer.new

    assert_raises(Errno::EADDRINUSE) { TCPServer.new(SystemTestServer::HOST, server.port) }
    assert_raises(Errno::ECONNREFUSED) { TCPSocket.new(SystemTestServer::HOST, server.port) }
  end

  test "dynamic responses are never cached across tests while digested assets keep their cache headers" do
    server = SystemTestServer.new
    serving = Thread.new do
      server.run ->(env) {
        [ 200, { "Cache-Control" => "public, max-age=3600", "ETag" => '"v1"', "Last-Modified" => "Sun, 27 Dec 2026 09:00:00 GMT" }, [ env["PATH_INFO"] ] ]
      }
    end

    dynamic_response = fetch_raw(server.port, "/briefing/releases")
    assert_match(/^cache-control: no-store\r$/i, dynamic_response)
    refute_match(/^etag:/i, dynamic_response)
    refute_match(/^last-modified:/i, dynamic_response)

    asset_response = fetch_raw(server.port, "/assets/application-abc123.js")
    assert_match(/^cache-control: public, max-age=3600\r$/i, asset_response)
    assert_match(/^etag: "v1"\r$/i, asset_response)
  ensure
    server.stop
    serving&.join
  end

  private
    def fetch(port, path = "/")
      fetch_raw(port, path).split("\r\n\r\n", 2).last
    end

    def fetch_raw(port, path = "/")
      Socket.tcp(SystemTestServer::HOST, port) do |socket|
        socket.write("GET #{path} HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
        socket.read
      end
    rescue Errno::ECONNREFUSED
      retry
    end
end
