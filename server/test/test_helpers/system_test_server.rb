require "puma"
require "puma/server"

class SystemTestServer
  HOST = "127.0.0.1"
  BACKLOG = 1024
  CACHEABLE_PREFIX = "/assets/"
  STRIPPED_CACHE_HEADERS = %w[cache-control etag last-modified].freeze

  attr_reader :port

  def initialize
    @socket = Socket.new(:INET, :STREAM)
    @socket.bind(Addrinfo.tcp(HOST, 0))
    @port = @socket.local_address.ip_port
  end

  def run(app)
    @puma = Puma::Server.new(no_store_dynamic(app), nil, min_threads: 0, max_threads: 4)
    @puma.binder.inherit_tcp_listener(HOST, port, listener)
    @puma.run.join
  end

  def stop
    @puma&.stop(true)
  end

  private
    def no_store_dynamic(app)
      ->(env) do
        status, headers, body = app.call(env)
        unless env["PATH_INFO"].to_s.start_with?(CACHEABLE_PREFIX)
          headers = headers.reject { |key, _| STRIPPED_CACHE_HEADERS.include?(key.downcase) }
          headers["cache-control"] = "no-store"
        end
        [ status, headers, body ]
      end
    end

    def listener
      @socket.setsockopt(Socket::IPPROTO_TCP, Socket::TCP_NODELAY, 1)
      @socket.listen(BACKLOG)
      @socket.autoclose = false
      TCPServer.for_fd(@socket.fileno)
    end
end
