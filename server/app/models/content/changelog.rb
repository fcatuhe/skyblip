class Content::Changelog
  SLUGS = {
    en: "whats-new",
    fr: "nouveautes",
    de: "neuigkeiten",
    es: "novedades",
    it: "novita",
    nl: "nieuws",
    pl: "nowosci",
    sv: "nyheter"
  }.freeze

  Entry = Data.define(:kind, :date, :title, :groups, :url) do
    def grouped? = groups.key?(:skypost)
    def badge_key = kind == :firmware && grouped? ? :firmware_all : kind
  end

  def self.path_for(locale = I18n.locale)
    locale = locale.to_sym
    slug = SLUGS.fetch(locale)
    if locale == I18n.default_locale
      "/#{slug}"
    else
      "/#{locale}/#{slug}"
    end
  end

  def self.alternates
    @alternates ||= SLUGS.keys.index_with { |locale| path_for(locale) }.freeze
  end

  attr_reader :locale, :entries

  def initialize(locale: I18n.locale)
    @locale = locale.to_sym
    @firmware_unavailable = false
    @entries = load_entries
  end

  def firmware_unavailable? = @firmware_unavailable

  private
    def load_entries
      (firmware_entries + site_entries).sort_by { |entry| [ entry.date, entry.kind == :firmware ? 1 : 0 ] }.reverse
    end

    def firmware_entries
      stable = Release.published.select(&:stable?)
      Release.changelog(stable, locale).map do |release, groups|
        Entry.new(
          kind: :firmware,
          date: release.committed_at.to_date,
          title: "skyBlip #{release.version}",
          groups: groups.transform_values { |changes| changes.map(&:text) },
          url: release.url
        )
      end
    rescue Release::Unavailable
      @firmware_unavailable = true
      []
    end

    def site_entries
      I18n.t("changelog.site_entries", locale:, default: []).map do |item|
        Entry.new(
          kind: :site,
          date: Date.iso8601(item.fetch(:date)),
          title: item.fetch(:title),
          groups: { nil => Array(item.fetch(:changes)) },
          url: nil
        )
      end
    end
end
