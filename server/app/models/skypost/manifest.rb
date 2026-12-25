class Skypost::Manifest
  def self.current(url_for_asset:)
    new(Release.skypost_shelf, url_for_asset:)
  end

  def initialize(pairs, url_for_asset:)
    @pairs = pairs
    @url_for_asset = url_for_asset
  end

  def as_json(*)
    entries = @pairs.map { |release, file| entry_for(release, file) }
    production_pair = @pairs.find { |release, _file| release.stable? }
    development_pair = @pairs.find { |release, _file| release.main_development? }
    {
      product: "skypost",
      latest: {
        production: production_pair ? entry_for(*production_pair) : nil,
        development: development_pair ? entry_for(*development_pair) : nil
      },
      releases: entries
    }
  end

  private
    def entry_for(release, file)
      entry = {
        tag: release.tag,
        version: release.version,
        track: release.track,
        key: release.key,
        committed_at: release.committed_at.utc.iso8601,
        file:,
        size: release.asset_size(file),
        sha256: release.asset_sha256(file),
        url: @url_for_asset.call(release, file)
      }
      factory = file.sub(/\.(?:signed\.)?bin\z/, ".factory.bin")
      if release.skypost_factory_files.include?(factory)
        entry.merge!(factory_file: factory, factory_size: release.asset_size(factory),
          factory_sha256: release.asset_sha256(factory), factory_url: @url_for_asset.call(release, factory))
      end
      entry
    end
end
