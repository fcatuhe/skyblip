require "fileutils"
require "securerandom"

module Skypost::StoredBinary
  extend ActiveSupport::Concern

  included do
    @cache_lock = Mutex.new
  end

  class_methods do
    def stored_binary(config_key, label:)
      @storage_config_key = config_key
      @storage_label = label
    end

    def current
      path = storage_path
      stat = File.stat(path)
      return nil unless stat.file?

      key = [ path.to_s, stat.mtime, stat.size, stat.ino ]
      @cache_lock.synchronize do
        if @cached_key == key
          return @cached_value
        end
      end

      value = from_binary(File.binread(path))
      @cache_lock.synchronize do
        @cached_key = key
        @cached_value = value
      end
    rescue Errno::ENOENT
      clear_cache(path)
      nil
    rescue Skypost::OgnDatabase::InvalidSource => error
      clear_cache(path)
      Rails.logger.warn "skyPost: ignoring unreadable stored #{@storage_label}: #{error.message}"
      nil
    end

    def storage_path
      Pathname.new(Rails.configuration.x.public_send(@storage_config_key))
    end

    def store(bytes)
      path = storage_path
      FileUtils.mkdir_p(path.dirname)
      temp = path.dirname.join(".#{path.basename}.#{Process.pid}.#{SecureRandom.hex(4)}.tmp")
      File.binwrite(temp, bytes)
      File.rename(temp, path)
    ensure
      File.delete(temp) if temp && File.exist?(temp)
    end

    private
      def clear_cache(path)
        @cache_lock.synchronize do
          if @cached_key&.first == path.to_s
            @cached_key = nil
            @cached_value = nil
          end
        end
      end
  end
end
