require_relative "firmware_changes"
require_relative "gh"

class ReleaseDraft
  NEWS = {
    "What's new" => "For pilots, in English: one \"- \" line per change they will notice. Delete the firmware pull requests below that they will not, and rewrite the rest for them.",
    "Nouveautés" => "Pour les pilotes, en français : une ligne « - » par changement qu'ils remarqueront. Supprimez les pull requests ci-dessous qu'ils ne remarqueront pas, et traduisez le reste pour eux.",
    "Neuigkeiten" => "Für Piloten, auf Deutsch: eine Zeile „- “ pro Änderung, die sie bemerken. Löschen Sie die Pull Requests unten, die sie nicht bemerken, und übersetzen Sie den Rest für sie.",
    "Novità" => "Per i piloti, in italiano: una riga « - » per ogni modifica che noteranno. Eliminate le pull request qui sotto che non noteranno e traducete il resto per loro.",
    "Novedades" => "Para los pilotos, en español: una línea «- » por cada cambio que notarán. Borre las pull requests de abajo que no notarán y traduzca el resto para ellos.",
    "Nyheter" => "För piloter, på svenska: en rad \"- \" per ändring de märker. Ta bort de pull requests nedan som de inte märker och översätt resten för dem.",
    "Nieuws" => "Voor piloten, in het Nederlands: één regel \"- \" per wijziging die ze merken. Verwijder de pull requests hieronder die ze niet merken en vertaal de rest voor hen.",
    "Nowości" => "Dla pilotów, po polsku: jedna linia \"- \" na każdą zauważalną zmianę. Usuń poniższe pull requesty, których nie zauważą, a resztę dla nich przetłumacz."
  }.freeze

  GROUPS = {
    skyblip: "skyBlip",
    skypost: "skyPost"
  }.freeze

  BETA = /-beta\.\d+\z/

  attr_reader :tag, :repository, :build

  def initialize(tag:, repository:, build:)
    @tag = tag
    @repository = repository
    @build = build
    raise ArgumentError, "The images say #{build}, which is not a build of #{tag}" unless build.start_with?("#{tag.delete_prefix("v").sub(BETA, "")}+")
  end

  def create(files)
    previous = previous_tag
    puts Gh.run("release", "create", tag, *Dir.children(files).sort.map { |file| File.join(files, file) },
                "--verify-tag", "--draft", *("--prerelease" if beta?), "--title", title, "--notes", news(previous), "--generate-notes",
                *([ "--notes-start-tag", previous ] if previous))
  end

  private
    def beta? = BETA.match?(tag)

    def title = beta? ? "skyBlip beta #{build}" : "skyBlip #{build}"

    def previous_tag
      Gh.run("release", "list", "-L", "100", "--exclude-drafts", "--exclude-pre-releases", "--json", "tagName", "--jq", ".[].tagName")
        .lines(chomp: true).find { |released| released.match?(/\Av\d/) && !released.match?(BETA) }
    end

    def news(previous)
      grouped = FirmwareChanges.new(repository:, tag:, previous:).titles_by_group
      sections = GROUPS.filter_map do |group, label|
        titles = grouped.fetch(group)
        "### #{label}\n\n#{titles.map { |title| "- #{title}" }.join("\n")}" if titles.any?
      end
      NEWS.map { |heading, guide| [ "## #{heading}", "<!-- #{guide} -->", *sections ].join("\n\n") }.join("\n\n")
    end
end
