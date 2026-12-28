require "test_helper"
require "open3"

class PunctuationSpacingTest < ActiveSupport::TestCase
  SCRIPT = Rails.root.join("bin/punctuation_spacing").to_s

  test "find passes when files use non-breaking spaces and ignores excluded directories" do
    Dir.mktmpdir do |dir|
      write_file(dir, "config/locales/fr.yml", <<~YAML)
        fr:
          greeting: "Bonjour\u00A0! Quoi de neuf\u00A0? «\u00A0Tout\u00A0»\u00A0: 80\u00A0%, 68\u00A0€, 738\u00A0kr, 288\u00A0zł."
          narrow: "Compatible\u202F: oui."
      YAML
      write_file(dir, "config/locales/nl.yml", <<~YAML)
        nl:
          price: "Vanaf €\u00A068, 80\u00A0%."
      YAML
      write_file(dir, "content/pages/about.fr.html.erb", <<~ERB)
        ---
        title: "À propos\u00A0: exemple"
        ---
        <p>Pourquoi&nbsp;? Parce que&nbsp;: 68&nbsp;€&nbsp;; «&nbsp;clair&nbsp;».</p>
      ERB
      write_file(dir, "config/locales/en.yml", "en:\n  ok: \"Hello : world ? €68 and 50%\"\n")
      write_file(dir, "vendor/ignored.fr.yml", "fr:\n  bad: \"Bonjour : monde ?\"\n")

      output, status = run_cli(dir, "find")

      assert status.success?, output
      assert_includes output, "no offenses"
    end
  end

  test "find reports line and column of each breaking space in French punctuation and cross-locale currency and percent" do
    Dir.mktmpdir do |dir|
      write_file(dir, "config/locales/fr.yml", <<~YAML)
        fr:
          line: "A : B ; C ? D ! « E » 80 % 68 € 50 £ 59,84 $ 738 kr 288 zł"
      YAML
      write_file(dir, "config/locales/nl.yml", <<~YAML)
        nl:
          line: "Vanaf € 68, £ 50, $ 59,84 en 80 %"
      YAML

      output, status = run_cli(dir)

      refute status.success?
      assert_match %r{config/locales/fr\.yml:2:11: " :"}, output
      assert_match %r{config/locales/fr\.yml:2:15: " ;"}, output
      assert_match %r{config/locales/fr\.yml:2:19: " \?"}, output
      assert_match %r{config/locales/fr\.yml:2:23: " !"}, output
      assert_match %r{config/locales/fr\.yml:2:26: "« "}, output
      assert_match %r{config/locales/fr\.yml:2:29: " »"}, output
      assert_match %r{config/locales/fr\.yml:2:34: " %"}, output
      assert_match %r{config/locales/fr\.yml:2:39: " €"}, output
      assert_match %r{config/locales/fr\.yml:2:44: " £"}, output
      assert_match %r{config/locales/fr\.yml:2:52: " \$"}, output
      assert_match %r{config/locales/fr\.yml:2:58: " kr"}, output
      assert_match %r{config/locales/fr\.yml:2:65: " zł"}, output
      assert_match %r{config/locales/nl\.yml:2:16: "€ "}, output
      assert_match %r{config/locales/nl\.yml:2:22: "£ "}, output
      assert_match %r{config/locales/nl\.yml:2:28: "\$ "}, output
      assert_match %r{config/locales/nl\.yml:2:41: " %"}, output
    end
  end

  test "find ignores code syntax, placeholders, timestamps, NMEA sentences, SVG text, and comments" do
    Dir.mktmpdir do |dir|
      write_file(dir, "config/locales/fr.yml", <<~YAML)
        fr:
          # commentaire : ignoré ?
          interpolated: "Utiliser %{name} et $PDSL avec %d." # autre : ignoré
          hours: "Émissions à :05, :20 et :40."
      YAML
      write_file(dir, "content/pages/page.fr.html.erb", <<~ERB)
        ---
        title: "Guide"
        ---
        <%# commentaire ERB : ignoré ? %>
        <!-- commentaire HTML : ignoré ? -->
        <%= link_to_page "articles", label_type: :nav, items: %w[one two] %>
        <%= flag ? "oui" : "non" %>
        <%= "Valeur \#{flag ? 'a' : 'b'}" %>
        <p>À :05, :20 et :40, la phrase $PDSL arrive. <a href="https://example.com/?a=1">How does it work?</a></p>
        <code>a : b ? c ; d 80 %</code>
        <pre>« brut » € 68</pre>
        <svg><text>A : B ?</text></svg>
      ERB

      output, status = run_cli(dir, "find")

      assert status.success?, output
      assert_includes output, "no offenses"
    end
  end

  test "replace converts YAML and ERB strings to U+00A0 and HTML body text to &nbsp; across locales while skipping excluded directories" do
    Dir.mktmpdir do |dir|
      write_file(dir, "config/locales/app.fr.yml", <<~YAML)
        fr:
          ask: "Lequel avez-vous ? Prix : 68 € (80 %)"
          block: |
            Première ligne : suite ?
      YAML
      write_file(dir, "config/locales/de.yml", <<~YAML)
        de:
          price: "Ab 68 €, 80 % verfügbar."
      YAML
      write_file(dir, "content/pages/guide.fr.html.erb", <<~ERB)
        ---
        title: "Guide : définition ?"
        ---
        <%= link_to_page "guide", label: "Qu'est-ce que c'est ?" %>
        <p>Un essai : « clair » ; oui ! 68 € et 50 £.</p>
        <code>garde : intact ?</code>
      ERB
      write_file(dir, "content/pages/buy.nl.html.erb", <<~ERB)
        ---
        title: "Kopen: vanaf € 68"
        ---
        <%= offer_link "€ 68", "/buy" %>
        <p>Vanaf € 68, £ 50, $ 59,84, 738 kr en 288 zł (80 %).</p>
      ERB
      write_file(dir, "tmp/ignored.fr.yml", "fr:\n  keep: \"A : B ?\"\n")

      output, status = run_cli(dir, "replace")

      assert status.success?, output
      assert_equal <<~YAML, File.read(File.join(dir, "config/locales/app.fr.yml"), encoding: "UTF-8")
        fr:
          ask: "Lequel avez-vous\u00A0? Prix\u00A0: 68\u00A0€ (80\u00A0%)"
          block: |
            Première ligne\u00A0: suite\u00A0?
      YAML
      assert_equal <<~YAML, File.read(File.join(dir, "config/locales/de.yml"), encoding: "UTF-8")
        de:
          price: "Ab 68\u00A0€, 80\u00A0% verfügbar."
      YAML
      assert_equal <<~ERB, File.read(File.join(dir, "content/pages/guide.fr.html.erb"), encoding: "UTF-8")
        ---
        title: "Guide\u00A0: définition\u00A0?"
        ---
        <%= link_to_page "guide", label: "Qu'est-ce que c'est\u00A0?" %>
        <p>Un essai&nbsp;: «&nbsp;clair&nbsp;»&nbsp;; oui&nbsp;! 68&nbsp;€ et 50&nbsp;£.</p>
        <code>garde : intact ?</code>
      ERB
      assert_equal <<~ERB, File.read(File.join(dir, "content/pages/buy.nl.html.erb"), encoding: "UTF-8")
        ---
        title: "Kopen: vanaf €\u00A068"
        ---
        <%= offer_link "€\u00A068", "/buy" %>
        <p>Vanaf €&nbsp;68, £&nbsp;50, $&nbsp;59,84, 738&nbsp;kr en 288&nbsp;zł (80&nbsp;%).</p>
      ERB
      assert_equal "fr:\n  keep: \"A : B ?\"\n", File.read(File.join(dir, "tmp/ignored.fr.yml"), encoding: "UTF-8")
      assert run_cli(dir, "find").last.success?
    end
  end

  test "unknown command prints usage and exits nonzero" do
    Dir.mktmpdir do |dir|
      output, status = run_cli(dir, "bogus")

      refute status.success?
      assert_includes output, "Usage: bin/punctuation_spacing [find|replace]"
    end
  end

  test "localized files in the server repository have no punctuation spacing offenses" do
    output, status = run_cli(Rails.root.to_s, "find")

    assert status.success?, output
    assert_includes output, "no offenses"
  end

  private
    def write_file(dir, relative, content)
      path = File.join(dir, relative)
      FileUtils.mkdir_p(File.dirname(path))
      File.write(path, content)
    end

    def run_cli(dir, *args)
      Open3.capture2e(RbConfig.ruby, SCRIPT, *args, chdir: dir)
    end
end
