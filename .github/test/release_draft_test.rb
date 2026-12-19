require "minitest/autorun"
require "fileutils"
require "json"
require "open3"
require "rbconfig"
require "tmpdir"

class ReleaseDraftTest < Minitest::Test
  parallelize_me!
  ROOT = File.expand_path("../..", __dir__)
  GENERATED = <<~NOTES.chomp
    ## What's Changed
    * fix(adsl): keep the climb rate fresh by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/1
    * content: scope the pledge by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/2
    * infra: build the image with mkuf2 by @dependabot[bot] in https://github.com/fcatuhe/skyblip/pull/3

    **Full Changelog**: https://github.com/fcatuhe/skyblip/compare/v0.8.0...v0.9.0
  NOTES
  PULL_REQUEST_FILES = { "1" => %w[server/app/models/unit.rb firmware/protocols/adsl/encoder.cpp], "2" => %w[server/content/pages/pledge.html.erb],
                         "3" => %w[scripts/mkuf2.py] }.freeze
  ENGLISH_GUIDE = "<!-- For pilots, in English: one \"- \" line per change they will notice. Delete the firmware pull requests below that they will not, and rewrite the rest for them. -->".freeze
  FRENCH_GUIDE = "<!-- Pour les pilotes, en français : une ligne « - » par changement qu'ils remarqueront. Supprimez les pull requests ci-dessous qu'ils ne remarqueront pas, et traduisez le reste pour eux. -->".freeze
  GERMAN_GUIDE = "<!-- Für Piloten, auf Deutsch: eine Zeile „- “ pro Änderung, die sie bemerken. Löschen Sie die Pull Requests unten, die sie nicht bemerken, und übersetzen Sie den Rest für sie. -->".freeze
  ITALIAN_GUIDE = "<!-- Per i piloti, in italiano: una riga « - » per ogni modifica che noteranno. Eliminate le pull request qui sotto che non noteranno e traducete il resto per loro. -->".freeze
  SPANISH_GUIDE = "<!-- Para los pilotos, en español: una línea «- » por cada cambio que notarán. Borre las pull requests de abajo que no notarán y traduzca el resto para ellos. -->".freeze
  SWEDISH_GUIDE = "<!-- För piloter, på svenska: en rad \"- \" per ändring de märker. Ta bort de pull requests nedan som de inte märker och översätt resten för dem. -->".freeze
  DUTCH_GUIDE = "<!-- Voor piloten, in het Nederlands: één regel \"- \" per wijziging die ze merken. Verwijder de pull requests hieronder die ze niet merken en vertaal de rest voor hen. -->".freeze
  POLISH_GUIDE = "<!-- Dla pilotów, po polsku: jedna linia \"- \" na każdą zauważalną zmianę. Usuń poniższe pull requesty, których nie zauważą, a resztę dla nich przetłumacz. -->".freeze

  FAKE_GH = <<~'RUBY'.freeze
    #!#{RbConfig.ruby} --disable-gems
    require "json"
    state = ENV.fetch("FAKE_GH_STATE")
    arguments = ARGV.map { |arg| File.file?(arg) ? File.basename(arg) : arg.dup.force_encoding(Encoding::UTF_8) }
    File.open(File.join(state, "calls"), "a") { |log| log.puts JSON.generate(arguments) }
    case ARGV.first(2)
    in [ "release", "list" ] then puts File.read(File.join(state, "tags"))
    in [ "api", "--paginate" ] then puts JSON.parse(ENV.fetch("FAKE_GH_FILES")).fetch(ARGV[2][%r{/pulls/(\d+)/files\z}, 1])
    in [ "api", _ ] then puts ENV.fetch("FAKE_GH_GENERATED"), ""
    in [ "release", "create" ] then nil
    end
  RUBY

  def test_the_draft_lists_every_firmware_pull_request_since_the_last_release_in_every_language
    Dir.mktmpdir do |root|
      run = draft(root, tags: %w[bravo-v0.8.1 v0.8.0 v0.7.0])

      assert run.success, run.output
      assert_equal [ "api", "repos/fcatuhe/skyblip/releases/generate-notes", "-f", "tag_name=v0.9.0", "-f", "previous_tag_name=v0.8.0",
                     "--jq", ".body" ], run.generated.first
      changes = "- fix(adsl): keep the climb rate fresh\n- infra: build the image with mkuf2"
      assert_equal [ [ "release", "create", "v0.9.0", "SHA256SUMS", "skyblip-go-0.9.0.signed.bin", "--verify-tag", "--draft",
                       "--title", "skyBlip 0.9.0+4200", "--notes",
                       "## What's new\n\n#{ENGLISH_GUIDE}\n\n#{changes}\n\n## Nouveautés\n\n#{FRENCH_GUIDE}\n\n#{changes}\n\n" \
                       "## Neuigkeiten\n\n#{GERMAN_GUIDE}\n\n#{changes}\n\n## Novità\n\n#{ITALIAN_GUIDE}\n\n#{changes}\n\n" \
                       "## Novedades\n\n#{SPANISH_GUIDE}\n\n#{changes}\n\n## Nyheter\n\n#{SWEDISH_GUIDE}\n\n#{changes}\n\n" \
                       "## Nieuws\n\n#{DUTCH_GUIDE}\n\n#{changes}\n\n## Nowości\n\n#{POLISH_GUIDE}\n\n#{changes}",
                       "--generate-notes", "--notes-start-tag", "v0.8.0" ] ], run.creates
    end
  end

  def test_a_release_after_only_product_releases_lets_github_choose_where_the_notes_start
    Dir.mktmpdir do |root|
      run = draft(root, tags: %w[bravo-v0.2.0], generated: "## What's Changed\n* content: scope the pledge by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/2\n")

      assert run.success, run.output
      assert_equal [ "api", "repos/fcatuhe/skyblip/releases/generate-notes", "-f", "tag_name=v0.9.0", "--jq", ".body" ], run.generated.first
      create = run.creates.first
      assert_equal "## What's new\n\n#{ENGLISH_GUIDE}\n\n## Nouveautés\n\n#{FRENCH_GUIDE}\n\n## Neuigkeiten\n\n#{GERMAN_GUIDE}\n\n" \
                   "## Novità\n\n#{ITALIAN_GUIDE}\n\n## Novedades\n\n#{SPANISH_GUIDE}\n\n## Nyheter\n\n#{SWEDISH_GUIDE}\n\n" \
                   "## Nieuws\n\n#{DUTCH_GUIDE}\n\n## Nowości\n\n#{POLISH_GUIDE}", create[create.index("--notes") + 1]
      assert_equal "--generate-notes", create.last
    end
  end

  def test_a_beta_is_drafted_as_a_pre_release_with_the_changes_since_the_last_release
    Dir.mktmpdir do |root|
      run = draft(root, tags: %w[v0.9.0-beta.1 v0.8.0], tag: "v0.9.0-beta.2")

      assert run.success, run.output
      create = run.creates.first
      assert_equal [ "release", "create", "v0.9.0-beta.2" ], create.first(3)
      assert_equal [ "--verify-tag", "--draft", "--prerelease", "--title", "skyBlip beta 0.9.0+4200", "--notes" ], create[create.index("--verify-tag"), 6]
      assert_equal [ "--notes-start-tag", "v0.8.0" ], create.last(2)
    end
  end

  def test_a_build_of_another_version_stops_the_draft
    Dir.mktmpdir do |root|
      run = draft(root, tags: %w[v0.8.0], build: "0.8.9+4200")

      refute run.success
      assert_match "The images say 0.8.9+4200, which is not a build of v0.9.0", run.output
      assert_empty run.creates
    end
  end

  private
    Run = Struct.new(:success, :output, :calls) do
      def creates = calls.select { |call| call.first(2) == %w[release create] }
      def generated = calls.select { |call| call.first(2) == [ "api", "repos/fcatuhe/skyblip/releases/generate-notes" ] }
    end

    def draft(root, tags:, generated: GENERATED, tag: "v0.9.0", build: "0.9.0+4200")
      files, state = %w[release gh].map { |name| File.join(root, name).tap { |dir| FileUtils.mkdir_p(dir) } }
      %w[skyblip-go-0.9.0.signed.bin SHA256SUMS].each { |file| File.write(File.join(files, file), file) }
      File.write(File.join(state, "tags"), tags.map { |tag| "#{tag}\n" }.join)
      File.write(File.join(state, "calls"), "")
      File.write(File.join(state, "gh"), FAKE_GH.sub('#{RbConfig.ruby}', RbConfig.ruby))
      File.chmod(0o755, File.join(state, "gh"))

      env = { "PATH" => "#{state}:#{ENV.fetch("PATH")}", "HOME" => ENV.fetch("HOME"), "FAKE_GH_STATE" => state, "GITHUB_REF_NAME" => tag,
              "GH_REPO" => "fcatuhe/skyblip", "RELEASE_BUILD" => build, "FAKE_GH_GENERATED" => generated, "FAKE_GH_FILES" => JSON.generate(PULL_REQUEST_FILES) }
      output, status = Open3.capture2e(env, RbConfig.ruby, "--disable-gems", File.join(ROOT, "scripts/release_draft.rb"), files, unsetenv_others: true)
      Run.new(status.success?, output, File.readlines(File.join(state, "calls")).map { |line| JSON.parse(line) })
    end
end
