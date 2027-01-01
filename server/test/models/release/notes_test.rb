require "test_helper"

class Release::NotesTest < ActiveSupport::TestCase
  NOTES = <<~MARKDOWN.freeze
    ## What's new

    <!-- For pilots, in English. -->
    - The alarm warbles across 4 kHz.
    * Traffic is drawn over the readings.

    ## Nouveautés

    - L'alarme module autour de 4 kHz.

    ## What's Changed
    * feat(alarm): warble the advisory by @fcatuhe in https://github.com/fcatuhe/skyblip/pull/130
    * a line by hand

    **Full Changelog**: https://github.com/fcatuhe/skyblip/compare/v0.1.0...v0.2.0
  MARKDOWN

  test "the news is read in the pilot's language, under its own heading" do
    notes = Release::Notes.new(NOTES)

    assert_equal [ "The alarm warbles across 4 kHz.", "Traffic is drawn over the readings." ], notes.news(:en).map(&:text)
    assert_equal [ "L'alarme module autour de 4 kHz." ], notes.news("fr").map(&:text)
    assert_equal [ nil ], notes.news(:fr).map(&:url).uniq
  end

  test "the news is read in German, Italian and Spanish under their own headings" do
    notes = Release::Notes.new("## What's new\n\n- The alarm warbles.\n\n## Neuigkeiten\n\n- Der Alarm trillert.\n\n" \
                               "## Novità\n\n- L'allarme trilla.\n\n## Novedades\n\n- La alarma trina.\n")

    assert_equal [ "Der Alarm trillert." ], notes.news(:de).map(&:text)
    assert_equal [ "L'allarme trilla." ], notes.news(:it).map(&:text)
    assert_equal [ "La alarma trina." ], notes.news(:es).map(&:text)
  end

  test "a heading for every language the briefing speaks" do
    assert_equal I18n.available_locales.sort, Release::Notes::NEWS_HEADINGS.keys.sort
  end

  test "news not written in French falls back to the English, and notes left as the draft's comments say nothing" do
    english_only = Release::Notes.new("## What's new\n\n- The alarm warbles.\n\n## Nouveautés\n\n<!-- - Pour les pilotes. -->\n")

    assert_equal [ "The alarm warbles." ], english_only.news(:fr).map(&:text)
    assert_empty Release::Notes.new("## What's new\r\n\r\n<!--\r\n- For pilots.\r\n-->\r\n").news(:en)
  end

  test "a stable release's draft opens on the headings the briefing reads" do
    require Rails.root.join("../lib/release_draft").to_s

    assert_equal Release::Notes::NEWS_HEADINGS.values, ReleaseDraft::NEWS.keys
    assert_equal Release::Notes::GROUP_HEADINGS, ReleaseDraft::GROUPS
  end

  test "skyBlip and skyPost subheadings split the news per group, while unheaded bullets belong to skyBlip" do
    split = Release::Notes.new(<<~MARKDOWN)
      ## What's new

      ### skyBlip
      - Connect over USB cable.

      ### skyPost
      - Display METAR QNH on the station.

      ## Nouveautés

      ### skyBlip
      - Connexion par câble USB.

      ### skyPost
      - Affichage du QNH METAR sur la station.
    MARKDOWN

    assert_equal %i[skyblip skypost], split.news_by_group(:en).keys
    assert_equal [ "Connect over USB cable." ], split.news(:en, group: :skyblip).map(&:text)
    assert_equal [ "Display METAR QNH on the station." ], split.news(:en, group: :skypost).map(&:text)
    assert_equal [ "Connexion par câble USB." ], split.news(:fr, group: :skyblip).map(&:text)
    assert_equal [ "Affichage du QNH METAR sur la station." ], split.news(:fr, group: :skypost).map(&:text)
    assert_equal [ "Connect over USB cable.", "Display METAR QNH on the station." ], split.news(:en).map(&:text)

    legacy = Release::Notes.new(NOTES)
    assert_equal [ :skyblip ], legacy.news_by_group(:en).keys
    assert_equal [ "The alarm warbles across 4 kHz.", "Traffic is drawn over the readings." ], legacy.news(:en, group: :skyblip).map(&:text)
    assert_empty legacy.news(:en, group: :skypost)
  end

  test "a missing group translation falls back to English per group, and heading case is forgiven" do
    partial = Release::Notes.new(<<~MARKDOWN)
      ## What's new

      ### skyblip
      - USB link.

      ### SkyPost
      - METAR QNH.

      ## Nouveautés

      ### skyBlip
      - Lien USB.
    MARKDOWN

    assert_equal [ "Lien USB." ], partial.news(:fr, group: :skyblip).map(&:text)
    assert_equal [ "METAR QNH." ], partial.news(:fr, group: :skypost).map(&:text)
  end

  test "the technical changes link each pull request, and keep a line written by hand as it is" do
    changes = Release::Notes.new(NOTES).technical

    assert_equal [ "feat(alarm): warble the advisory", "a line by hand" ], changes.map(&:text)
    assert_equal [ "https://github.com/fcatuhe/skyblip/pull/130", nil ], changes.map(&:url)
  end

  test "a pull request link outside the repository is kept as text" do
    change = Release::Notes.new("## What's Changed\n* fix: x by @a in https://evil.example/fcatuhe/skyblip/pull/1\n").technical.first

    assert_nil change.url
    assert_equal "fix: x by @a in https://evil.example/fcatuhe/skyblip/pull/1", change.text
  end
end
