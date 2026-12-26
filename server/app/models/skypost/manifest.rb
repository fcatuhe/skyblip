class Skypost::Manifest
  VERSION = /\A\d+\.\d+\.\d+(?:\+\d+)?\z/
  LONGEST_VERSION = 21
  LONGEST_URL = 191

  def self.current(url_for_asset:)
    new(Release.skypost_shelf, url_for_asset:)
  end

  def initialize(pairs, url_for_asset:)
    @pairs = pairs
    @url_for_asset = url_for_asset
  end

  def as_json(*)
    {
      product: "skypost",
      latest: { production: latest(&:stable?), development: latest(&:main_development?) }
    }
  end

  private
    def latest(&track)
      @pairs.lazy.select { |release, _file| track.call(release) }.filter_map { |release, file| entry_for(release, file) }.first
    end

    def entry_for(release, file)
      version = release.build || release.version
      url = @url_for_asset.call(release, file)
      if release.verifiable?(file) && readable?(version, url)
        { version:, size: release.asset_size(file), sha256: release.asset_sha256(file), url: }
      end
    end

    def readable?(version, url)
      VERSION.match?(version.to_s) && version.length <= LONGEST_VERSION && url.bytesize <= LONGEST_URL
    end
end
