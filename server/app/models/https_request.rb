require "net/http"

class HttpsRequest
  ERRORS = [
    Timeout::Error, SocketError, IOError, SystemCallError, OpenSSL::SSL::SSLError,
    URI::InvalidURIError, Net::HTTPBadResponse, Net::ProtocolError
  ].freeze

  def self.get(uri, allowed_hosts:, max_bytes:, error_class:, label:, headers: {}, read_timeout: 20, redirects: nil, deadline: nil)
    if deadline
      Timeout.timeout(deadline) { request(uri, allowed_hosts:, max_bytes:, error_class:, label:, headers:, read_timeout:, redirects:) }
    else
      request(uri, allowed_hosts:, max_bytes:, error_class:, label:, headers:, read_timeout:, redirects:)
    end
  rescue Timeout::Error => error
    if deadline
      raise error_class, "#{label} request did not finish within #{deadline} seconds"
    else
      raise error_class, "#{label} request failed: #{error.class}"
    end
  rescue *ERRORS => error
    raise error_class, "#{label} request failed: #{error.class}"
  end

  def self.request(uri, allowed_hosts:, max_bytes:, error_class:, label:, headers:, read_timeout:, redirects:)
    unless uri.scheme == "https" && allowed_hosts.include?(uri.host) && uri.userinfo.nil?
      raise error_class, "Unexpected #{label} destination"
    end

    response = Net::HTTP.start(uri.host, uri.port, use_ssl: true, open_timeout: 5, read_timeout:, write_timeout: 5) do |http|
      get_request = Net::HTTP::Get.new(uri)
      headers.each { |name, value| get_request[name] = value }
      http.request(get_request) do |reply|
        body = +"".b
        reply.read_body do |chunk|
          body << chunk
          raise error_class, "#{label} response exceeds size limit" if body.bytesize > max_bytes
        end
        reply.body = body
      end
    end

    if redirects && response.is_a?(Net::HTTPRedirection) && !response.is_a?(Net::HTTPNotModified)
      raise error_class, "Too many #{label} redirects" unless redirects.positive?

      location = response["location"]
      raise error_class, "#{label} redirect without a location" unless location

      request(URI.join(uri, location), allowed_hosts:, max_bytes:, error_class:, label:, headers:, read_timeout:, redirects: redirects - 1)
    else
      response
    end
  end
  private_class_method :request
end
