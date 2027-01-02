require "rubygems/package"

module Maxmind
  class Archive
    MAX_MMDB_BYTES = 256.megabytes
    CHUNK_BYTES = 64.kilobytes
    MAX_OTHER_BYTES = 1.megabyte
    MAX_ENTRIES = 64

    def initialize(data, checksum:, max_bytes: MAX_MMDB_BYTES)
      @data = data
      @checksum = checksum
      @max_bytes = max_bytes
    end

    def extract_to(path)
      verify_checksum
      Tempfile.create([ File.basename(path), ".download" ], File.dirname(path), binmode: true) do |download|
        download.write(mmdb)
        download.close
        File.rename(download.path, path)
      end
    end

    private
      def verify_checksum
        actual = Digest::SHA256.hexdigest(@data)
        unless actual == @checksum
          raise Maxmind::ChecksumError, "expected #{@checksum}, got #{actual}"
        end
      end

      def mmdb
        gzip = Zlib::GzipReader.new(StringIO.new(@data))
        entries = 0
        other_bytes = 0
        Gem::Package::TarReader.new(gzip) do |tar|
          tar.each do |entry|
            entries += 1
            if entries > MAX_ENTRIES
              raise Maxmind::ExtractionError, "archive exceeds entry limit"
            end

            if entry.file? && entry.full_name.end_with?(".mmdb")
              return read_bounded(entry)
            end

            other_bytes += entry.size
            if other_bytes > MAX_OTHER_BYTES
              raise Maxmind::ExtractionError, "archive exceeds non-database size limit"
            end
          end
        end

        raise Maxmind::ExtractionError, "no .mmdb file found in archive"
      rescue Zlib::Error, Gem::Package::TarInvalidError => error
        raise Maxmind::ExtractionError, error.message
      ensure
        gzip&.close
      end

      def read_bounded(entry)
        raise Maxmind::ExtractionError, "mmdb exceeds #{@max_bytes} bytes" if entry.size > @max_bytes

        bytes = +"".b
        while (chunk = entry.read(CHUNK_BYTES))
          bytes << chunk
          if bytes.bytesize > @max_bytes
            raise Maxmind::ExtractionError, "mmdb exceeds #{@max_bytes} bytes"
          end
        end
        bytes
      end
  end
end
