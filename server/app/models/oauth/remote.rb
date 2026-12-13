require "ipaddr"
require "net/http"
require "resolv"
require "time"

module OAuth::Remote
  TIMEOUT = 5
  DEADLINE = 10
  MAX_BYTES = 16.kilobytes
  MIN_CACHE = 5.minutes
  MAX_CACHE = 1.day
  JSON_CONTENT_TYPE = %r{\Aapplication/(?:.+\+)?json\z}i
  BLOCKED_NETWORKS = %w[
    0.0.0.0/8 10.0.0.0/8 100.64.0.0/10 127.0.0.0/8 169.254.0.0/16 172.16.0.0/12
    192.0.0.0/24 192.0.2.0/24 192.168.0.0/16 198.18.0.0/15 198.51.100.0/24 203.0.113.0/24
    224.0.0.0/4 240.0.0.0/4
    ::/96 64:ff9b::/96 64:ff9b:1::/48 100::/64 2001::/32 2001:2::/48 2001:db8::/32
    2002::/16 ::ffff:0:0:0/96 fc00::/7 fe80::/10 fec0::/10 ff00::/8
  ].map { IPAddr.new(it) }.freeze
  UNREADABLE = [
    Timeout::Error, SocketError, SystemCallError, IOError, OpenSSL::SSL::SSLError,
    Net::HTTPBadResponse, Net::HTTPHeaderSyntaxError, Zlib::Error, Resolv::ResolvError
  ].freeze

  Response = Data.define(:json, :expires_at)

  class Unreadable < StandardError; end

  class << self
    def fetch(uri)
      body, expires_at = Timeout.timeout(DEADLINE) { read(uri, public_address(uri.hostname)) }
      Response.new(json: JSON.parse(body), expires_at:)
    rescue Timeout::Error
      raise Unreadable, "skyBlip could not read #{uri} within #{DEADLINE} seconds"
    rescue JSON::ParserError => error
      raise Unreadable, "skyBlip could not read #{uri}: #{error.message}"
    end

    def resolve(host)
      return [ host ] if ip_literal?(host)

      Resolv::DNS.open do |dns|
        dns.timeouts = TIMEOUT
        Resolv.new([ Resolv::Hosts.new, dns ]).getaddresses(host)
      end
    end

    private
      def public_address(host)
        addresses = resolve(host)
        raise Unreadable, "skyBlip could not resolve #{host}" if addresses.empty?
        raise Unreadable, "skyBlip does not read from private address #{host}" if addresses.any? { blocked_address?(it) }

        addresses.min_by { IPAddr.new(it).ipv4? ? 0 : 1 }
      rescue *UNREADABLE => error
        raise Unreadable, "skyBlip could not resolve #{host}: #{error.message}"
      end

      def ip_literal?(host)
        IPAddr.new(host)
        true
      rescue IPAddr::InvalidAddressError
        false
      end

      def blocked_address?(address)
        ip = IPAddr.new(address)
        ip = ip.native if ip.ipv4_mapped?
        BLOCKED_NETWORKS.any? { it.include?(ip) }
      rescue IPAddr::InvalidAddressError
        true
      end

      def read(uri, ipaddr)
        http = Net::HTTP.new(uri.hostname, uri.port, nil)
        http.use_ssl = true
        http.ipaddr = ipaddr
        http.open_timeout = TIMEOUT
        http.read_timeout = TIMEOUT
        http.write_timeout = TIMEOUT

        http.start do |connection|
          connection.request(Net::HTTP::Get.new(uri, "Accept" => "application/json")) do |response|
            if !response.is_a?(Net::HTTPOK)
              raise Unreadable, "#{uri} answered #{response.code}"
            elsif !response.content_type.to_s.match?(JSON_CONTENT_TYPE)
              raise Unreadable, "#{uri} answered #{response.content_type.inspect}, not JSON"
            else
              return [ bounded(response, uri), expiry_of(response) ]
            end
          end
        end
      rescue *UNREADABLE => error
        raise Unreadable, "skyBlip could not read #{uri}: #{error.message}"
      end

      def bounded(response, uri)
        body = +""
        response.read_body do |chunk|
          body << chunk
          raise Unreadable, "#{uri} is larger than the #{MAX_BYTES / 1.kilobyte} KB skyBlip reads" if body.bytesize > MAX_BYTES
        end
        body
      end

      def expiry_of(response)
        Time.current + cache_ttl(response).to_f.clamp(MIN_CACHE.to_f, MAX_CACHE.to_f)
      end

      def cache_ttl(response)
        cache_control = response["Cache-Control"].to_s
        if cache_control.match?(/\b(?:no-store|no-cache)\b/i)
          MIN_CACHE
        elsif (max_age = cache_control[/(?:\A|[\s,])max-age=(\d+)/i, 1])
          max_age.to_i.seconds
        elsif response["Expires"].present?
          Time.httpdate(response["Expires"]) - Time.current
        else
          MAX_CACHE
        end
      rescue ArgumentError
        MAX_CACHE
      end
  end
end
