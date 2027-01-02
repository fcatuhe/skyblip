require "net/http"
require "timeout"

module Maxmind
  class GeoliteCityDatabase
    BASE_URL = "https://download.maxmind.com/geoip/databases/GeoLite2-City/download".freeze
    ALLOWED_AUTH_HOST = "download.maxmind.com".freeze
    ALLOWED_REDIRECT_HOST = /\A(?:download\.maxmind\.com|[a-z0-9-]+(?:\.[a-z0-9-]+)*\.(?:maxmind\.com|r2\.cloudflarestorage\.com))\z/i
    OPEN_TIMEOUT = 10
    READ_TIMEOUT = 30
    WRITE_TIMEOUT = 10
    DEADLINE = 120
    MAX_ARCHIVE_BYTES = 100.megabytes
    MAX_CHECKSUM_BYTES = 4.kilobytes
    CHECKSUM = /\A[0-9a-f]{64}\z/

    CACHE_LOCK = Mutex.new

    class << self
      def update_now = new.update

      def lookup(ip) = reader&.lookup(ip)

      private
        def reader
          path = database_path
          stat = File.stat(path)
          return nil unless stat.file?

          key = [ path.to_s, stat.mtime, stat.size, stat.ino ]
          CACHE_LOCK.synchronize do
            if @cached_key == key
              return @reader
            end
          end

          loaded = MaxMindDB.new(path.to_s)
          CACHE_LOCK.synchronize do
            @cached_key = key
            @reader = loaded
          end
        rescue Errno::ENOENT
          CACHE_LOCK.synchronize do
            if @cached_key&.first == path.to_s
              @cached_key = nil
              @reader = nil
            end
          end
          nil
        end

        def database_path = Rails.configuration.x.geolite_city_database
    end

    def update
      if stale?
        download
        Rails.logger.info "[MaxMind] Database updated (#{build_date})"
      else
        Rails.logger.info "[MaxMind] Database is up to date (#{build_date})"
      end
    end

    private
      def stale?
        !database_path.exist? || remote_last_modified > local_last_modified
      end

      def download
        tar_gz = fetch("#{BASE_URL}?suffix=tar.gz", max_bytes: MAX_ARCHIVE_BYTES)
        checksum = fetch("#{BASE_URL}?suffix=tar.gz.sha256", max_bytes: MAX_CHECKSUM_BYTES).split(/\s+/).first
        unless CHECKSUM.match?(checksum.to_s)
          raise Maxmind::ChecksumError, "invalid checksum format"
        end

        Maxmind::Archive.new(tar_gz, checksum:).extract_to(database_path)

        FileUtils.touch(database_path, mtime: remote_last_modified)
      end

      def build_date
        Time.at(disk_build_epoch).utc
      end

      def disk_build_epoch
        MaxMindDB.new(database_path.to_s).metadata.fetch("build_epoch")
      end

      def remote_last_modified
        @remote_last_modified ||= Time.parse(head("#{BASE_URL}?suffix=tar.gz")["last-modified"])
      end

      def local_last_modified
        File.mtime(database_path)
      end

      def fetch(url, max_bytes:)
        Timeout.timeout(DEADLINE, Net::ReadTimeout) do
          response_to(Net::HTTP::Get, url, max_bytes:).body
        end
      end

      def head(url)
        Timeout.timeout(DEADLINE, Net::ReadTimeout) do
          response_to(Net::HTTP::Head, url, max_bytes: MAX_CHECKSUM_BYTES)
        end
      end

      def response_to(method, url, authenticated: true, redirects: 3, max_bytes: MAX_ARCHIVE_BYTES)
        uri = validate_uri(url, authenticated:)
        request = method.new(uri)
        request.basic_auth(account_id, license_key) if authenticated

        response = Net::HTTP.start(uri.host, uri.port, use_ssl: true, open_timeout: OPEN_TIMEOUT, read_timeout: READ_TIMEOUT, write_timeout: WRITE_TIMEOUT) do |http|
          http.request(request) do |reply|
            body = +"".b
            reply.read_body do |chunk|
              body << chunk
              if body.bytesize > max_bytes
                raise Maxmind::DownloadError, "response exceeds #{max_bytes} bytes"
              end
            end
            reply.body = body
          end
        end

        if response.is_a?(Net::HTTPRedirection)
          raise Maxmind::DownloadError, "too many redirects" unless redirects.positive?

          location = response["location"]
          raise Maxmind::DownloadError, "redirect without location" if location.blank?

          next_url = URI.join(uri, location).to_s
          response_to(method, next_url, authenticated: false, redirects: redirects - 1, max_bytes:)
        else
          response.value
          response
        end
      rescue URI::InvalidURIError => error
        raise Maxmind::DownloadError, error.message
      end

      def validate_uri(url, authenticated:)
        uri = URI(url)
        allowed = authenticated ? uri.host == ALLOWED_AUTH_HOST : ALLOWED_REDIRECT_HOST.match?(uri.host.to_s)
        unless uri.scheme == "https" && uri.port == 443 && uri.userinfo.nil? && allowed
          raise Maxmind::DownloadError, "unexpected download destination"
        end

        uri
      end

      def database_path = Rails.configuration.x.geolite_city_database

      def account_id = Rails.application.credentials.dig(:maxmind, :account_id)

      def license_key = Rails.application.credentials.dig(:maxmind, :license_key)
  end
end
