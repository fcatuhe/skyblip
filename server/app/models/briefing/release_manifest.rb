class Briefing::ReleaseManifest
  FRESH_FOR = 5.minutes

  def self.current(locale: I18n.locale)
    Rails.cache.fetch([ "briefing/releases", locale.to_s ], expires_in: FRESH_FOR) { new(Release.published, locale:).as_json }
  end

  def initialize(releases, locale: I18n.locale)
    @releases = releases
    @locale = locale
  end

  def as_json(*)
    {
      products: Briefing::Product.all.to_h { |product| [ product.code, { artifacts: product.artifact_kinds.index_with { artifact(product, it) } } ] },
      beta_builds: Release.beta_builds(@releases),
      changelog:
    }.as_json
  end

  def images
    builds = Briefing::Product.all.sort_by(&:code).flat_map { |product| artifact(product, "signed")[:builds].map { |build| build.merge(product: product.code) } }
    newest_first(builds).partition { !it[:full] }.flatten
  end

  def installers(channel: nil)
    Briefing::Product.all.to_h { |product| [ product.code, offered(artifact(product, product.artifact_kinds.first), channel) ] }.compact_blank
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

    def changelog
      Release.changelog(@releases, @locale).map do |release, changes|
        { tag: release.tag, name: release.name, track: release.track, version: release.version, build: release.build, url: release.url, changes: changes.map(&:to_h) }
      end
    end

    def routes = Rails.application.routes.url_helpers
end
