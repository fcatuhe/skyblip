require "digest"

class SecurityHeaders
  PERMISSIONS_POLICY = [
    "accelerometer=()",
    "autoplay=()",
    "bluetooth=(self)",
    "camera=()",
    "display-capture=()",
    "encrypted-media=()",
    "fullscreen=(self)",
    "geolocation=()",
    "gyroscope=()",
    "hid=()",
    "idle-detection=()",
    "keyboard-map=()",
    "magnetometer=()",
    "microphone=()",
    "midi=()",
    "payment=()",
    "picture-in-picture=()",
    "screen-wake-lock=(self)",
    "serial=(self)",
    "usb=()",
    "web-share=()"
  ].join(", ").freeze

  BASELINE_HEADERS = {
    "x-content-type-options" => "nosniff",
    "x-frame-options" => "SAMEORIGIN",
    "referrer-policy" => "strict-origin-when-cross-origin",
    "permissions-policy" => PERMISSIONS_POLICY
  }.freeze

  DOCUMENT_TYPES = %w[
    text/html
    application/xhtml+xml
    application/xml
    text/xml
    image/svg+xml
  ].freeze

  def initialize(app, public_path: nil)
    @app = app
    @fallback_csp = build_fallback_csp(public_path)
  end

  def call(env)
    status, headers, body = @app.call(env)

    BASELINE_HEADERS.each do |name, value|
      set_if_missing(headers, name, value)
    end

    if document_response?(headers)
      set_if_missing(headers, "content-security-policy", @fallback_csp)
    end

    [ status, headers, body ]
  end

  private
    def set_if_missing(headers, name, value)
      unless headers.keys.any? { it.casecmp?(name) }
        headers[name] = value
      end
    end

    def document_response?(headers)
      content_type = headers.find { |key, _| key.casecmp?("content-type") }&.last.to_s
      media_type = content_type.split(";", 2).first.to_s.strip.downcase
      DOCUMENT_TYPES.include?(media_type)
    end

    def build_fallback_csp(public_path)
      script_src = inline_404_script_hash(public_path) || "'none'"
      "default-src 'none'; script-src #{script_src}; style-src 'unsafe-inline'; " \
        "img-src 'self' data:; frame-ancestors 'self'; base-uri 'none'; form-action 'none'"
    end

    def inline_404_script_hash(public_path)
      path = Pathname.new(public_path || Rails.public_path).join("404.html")
      return unless path.file?

      script = path.read[/<script>(.*?)<\/script>/m, 1]
      if script
        "'sha256-#{Digest::SHA256.base64digest(script)}'"
      end
    end
end
