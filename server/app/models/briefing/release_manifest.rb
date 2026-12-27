class Briefing::ReleaseManifest
  FRESH_FOR = 1.minute
  OTA_VERSION = /\A\d+\.\d+\.\d+(?:\+\d+)?\z/
  LONGEST_OTA_VERSION = 21
  LONGEST_OTA_URL = 191

  def initialize(releases)
    @releases = releases
  end

  def images
    builds = Briefing::Product.all.sort_by(&:code).flat_map { |product| artifact(product, "signed")[:builds].map { |build| build.merge(product: product.code) } }
    newest_first(builds).partition { !it[:full] }.flatten
  end

  def installers(channel: nil)
    Briefing::Product.all.to_h { |product| [ product.code, offered(artifact(product, product.artifact_kinds.first), channel) ] }.compact_blank
  end

  def latest_for(product_code, url_for_asset:)
    product = Briefing::Product.find(product_code)
    raise KeyError, "Unknown product #{product_code}" unless product

    candidates = @releases.sort_by(&:committed_at).reverse
    {
      product: product.code,
      latest: {
        production: latest_ota(candidates, product, url_for_asset:, &:stable?),
        development: latest_ota(candidates, product, url_for_asset:, &:main_development?)
      }
    }
  end

  private
    def artifact(product, kind)
      shelf = Release.shelf(@releases.select { usual_file(it, product, kind) })
      {
        latest: {
          release: latest(shelf.find(&:stable?), product, kind),
          beta: latest(shelf.find(&:beta?), product, kind),
          development: latest(shelf.find(&:main_development?), product, kind)
        },
        builds: shelf.sort_by(&:committed_at).reverse.flat_map { |release| files(release, product, kind).map { entry(release, it, product, kind) } }
      }
    end

    def offered(artifact, channel)
      latest = artifact[:latest]
      usual = latest[:release] || latest[:development]
      chosen = case channel
      when "development" then [ latest[:development], *artifact[:builds].select { it[:track] == "development" } ]
      when "beta" then [ (latest[:beta] if usual.nil? || latest[:beta].to_h[:committed_at].to_s > usual[:committed_at]) ]
      else []
      end
      [ *chosen, usual ].compact.uniq
    end

    def newest_first(builds) = builds.sort_by.with_index { |build, index| [ -Time.iso8601(build[:committed_at]).to_i, index ] }

    def latest(release, product, kind)
      entry(release, usual_file(release, product, kind), product, kind) if release
    end

    def latest_ota(releases, product, url_for_asset:, &track)
      releases.lazy.select(&track).filter_map { ota_entry(it, product, url_for_asset:) }.first
    end

    def ota_entry(release, product, url_for_asset:)
      file = usual_file(release, product, "signed")
      return unless file

      version = release.build || release.version
      url = url_for_asset.call(release, file)
      if readable_ota?(version, url)
        { version:, size: release.asset_size(file), sha256: release.asset_sha256(file), url: }
      end
    end

    def readable_ota?(version, url)
      OTA_VERSION.match?(version.to_s) && version.length <= LONGEST_OTA_VERSION && url.bytesize <= LONGEST_OTA_URL
    end

    def usual_file(release, product, kind) = files(release, product, kind).find { Release.kind_of(it) == "base" }

    def files(release, product, kind) = release.artifact_files(product.code, kind).select { release.verifiable?(it) }

    def entry(release, file, product, kind)
      {
        tag: release.tag, name: release.name, track: release.track, branch: release.branch?,
        version: release.version, build: release.build, committed_at: release.committed_at.utc.iso8601,
        board: product.board, kind:, full: Release.kind_of(file) == "full", class: product.image_class, key: release.key,
        file:, size: release.asset_size(file), sha256: release.asset_sha256(file),
        url: routes.release_asset_path(release_tag: release.tag, file:), release_url: release.url, usb_link: release.usb_link?(product.code)
      }
    end

    def routes = Rails.application.routes.url_helpers
end
