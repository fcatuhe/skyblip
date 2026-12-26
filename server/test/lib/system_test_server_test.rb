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

  private
    def fetch(port)
      Socket.tcp(SystemTestServer::HOST, port) do |socket|
        socket.write("GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
        socket.read.split("\r\n\r\n").last
      end
    rescue Errno::ECONNREFUSED
      retry
    end
end
