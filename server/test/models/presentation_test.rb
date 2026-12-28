require "test_helper"

class PresentationTest < ActiveSupport::TestCase
  test "generates an unguessable key and builds localized share URLs" do
    presentation = Presentation.new
    presentation.translations.build(
      locale: "en",
      title: "  Quarterly review  ",
      body: %(<section class="slide"><h1>One</h1></section><section><h1>Two</h1></section>)
    )
    presentation.translations.build(
      locale: "fr",
      title: "Bilan trimestriel",
      body: %(<section class="slide"><h1>Un</h1></section>)
    )
    presentation.save!

    en = presentation.translation_for(:en)
    fr = presentation.translation_for(:fr)

    assert_equal "Quarterly review", presentation.title
    assert_equal %w[en fr], presentation.locales
    assert_operator presentation.token.length, :>=, 24
    assert_equal 2, en.slides_count
    assert_equal 1, fr.slides_count
    assert_equal "https://skyblip.eu/presentations/quarterly-review?key=#{presentation.token}", en.share_url
    assert_equal "https://skyblip.eu/presentations/bilan-trimestriel?key=#{presentation.token}", fr.share_url
  end

  test "requires at least one valid website language with a title and blocks removing the last language" do
    empty = Presentation.new
    assert_not empty.valid?
    assert_includes empty.errors[:base], "Add at least one language"

    presentation = Presentation.new
    presentation.translations.build(locale: "xx", title: "Invalid locale")
    assert_not presentation.valid?

    sole = Presentation.new
    sole.translations.build(locale: "de", title: "Deutsch")
    sole.save!
    assert_not sole.translation_for(:de).destroy
    assert_includes sole.translation_for(:de).errors[:base], "A presentation must keep at least one language"
  end

  test "sanitizes HTML while preserving slides, inline styles and SVG" do
    html = <<~HTML
      <section class="slide" style="background: #fff" onclick="alert(1)">
        <script>alert(1)</script>
        <iframe src="https://evil.example"></iframe>
        <svg viewBox="0 0 100 40" preserveAspectRatio="xMidYMid meet">
          <defs><path id="arrow" d="M0 0 L10 10" /></defs>
          <use href="#arrow"></use>
          <rect x="0" y="0" width="100" height="40" onload="alert(2)" />
        </svg>
        <a href="javascript:alert(3)">Bad link</a>
        <a href="https://skyblip.eu">Good link</a>
        <img src="data:text/html,<script>alert(4)</script>" alt="bad">
        <img src="data:image/png;base64,iVBORw0KGgo=" alt="good">
      </section>
    HTML

    sanitized = Presentation::Markup.sanitize_html(html)

    assert_not_includes sanitized, "<script"
    assert_not_includes sanitized, "<iframe"
    assert_not_includes sanitized, "onclick"
    assert_not_includes sanitized, "onload"
    assert_not_includes sanitized, "javascript:"
    assert_not_includes sanitized, "data:text/html"
    assert_includes sanitized, %(style="background: #fff")
    assert_includes sanitized, %(viewBox="0 0 100 40")
    assert_includes sanitized, %(preserveAspectRatio="xMidYMid meet")
    assert_includes sanitized, %(href="#arrow")
    assert_includes sanitized, %(href="https://skyblip.eu")
    assert_includes sanitized, %(src="data:image/png;base64,iVBORw0KGgo=")
  end

  test "sanitizes CSS by removing @import and escaping < even when split or nested" do
    css = %(@im@import;port url("https://evil.example/a.css"); .slide { color: red; } </sty</stylele><meta http-equiv="refresh" content="0;url=https://evil.example">)

    sanitized = Presentation::Markup.sanitize_css(css)

    assert_not_includes sanitized, "@import"
    assert_not_includes sanitized, "<"
    assert_includes sanitized, "\\3c "
    assert_includes sanitized, ".slide { color: red; }"
  end

  test "strips SVG animation, foreignObject, template, noscript, external use href, Stimulus/Turbo attributes and unsafe srcset" do
    html = <<~HTML
      <section class="slide" data-controller="journal" data-action="click->presentation#chooseLanguage" data-presentation-locale-param="en" data-presentation-target="stage" data-presentation-id-value="1" data-turbo="false" data-turbo-frame="top" data-no-nav>
        <svg viewBox="0 0 100 40">
          <defs><path id="arrow" d="M0 0 L10 10" /></defs>
          <a href="#"><animate attributeName="href" to="javascript:alert(1)" /><set attributeName="href" to="javascript:alert(2)" /></a>
          <use href="#arrow"></use>
          <use href="https://evil.example/x.svg#arrow"></use>
          <use xlink:href="https://evil.example/y.svg#arrow"></use>
          <foreignObject><p>hidden</p></foreignObject>
        </svg>
        <template><p>tmpl</p></template>
        <noscript><p>nojs</p></noscript>
        <turbo-frame id="x" src="/admin/users"></turbo-frame>
        <turbo-stream action="remove" targets=".deck-overlay"></turbo-stream>
        <turbo-stream-source src="/stream"></turbo-stream-source>
        <turbo-cable-stream-source channel="Test"></turbo-cable-stream-source>
        <img srcset="javascript:alert(1) 1x" alt="bad">
        <img srcset="/ok.png 1x, data:text/html,bad 2x" alt="mixed">
        <img srcset="/ok.png 1x, data:image/png;base64,iVBORw0KGgo= 2x" alt="good">
      </section>
    HTML

    sanitized = Presentation::Markup.sanitize_html(html)

    assert_not_includes sanitized, "<animate"
    assert_not_includes sanitized, "<set"
    assert_not_includes sanitized, "<foreignobject"
    assert_not_includes sanitized, "<template"
    assert_not_includes sanitized, "<noscript"
    assert_not_includes sanitized, "<turbo-frame"
    assert_not_includes sanitized, "<turbo-stream"
    assert_not_includes sanitized, "<turbo-stream-source"
    assert_not_includes sanitized, "<turbo-cable-stream-source"
    assert_not_includes sanitized, "https://evil.example/x.svg#arrow"
    assert_not_includes sanitized, "https://evil.example/y.svg#arrow"
    assert_not_includes sanitized, "data-controller"
    assert_not_includes sanitized, "data-action"
    assert_not_includes sanitized, "data-presentation-locale-param"
    assert_not_includes sanitized, "data-presentation-target"
    assert_not_includes sanitized, "data-presentation-id-value"
    assert_not_includes sanitized, "data-turbo"
    assert_not_includes sanitized, "javascript:"
    assert_not_includes sanitized, "data:text/html"
    assert_includes sanitized, "data-no-nav"
    assert_includes sanitized, %(href="#arrow")
    assert_includes sanitized, %(srcset="/ok.png 1x, data:image/png;base64,iVBORw0KGgo= 2x")
  end

  test "strips CSS @import obfuscated with escapes or comments while keeping other rules" do
    css = <<~CSS
      /* keep me */
      @\\69 mport url("https://evil.example/a.css");
      @\\69\r\nmport url("https://evil.example/e.css");
      @\\000069mport "https://evil.example/b.css";
      @/*x*/import url("https://evil.example/c.css");
      @import/**/url("https://evil.example/d.css");
      @import/*x*/"https://evil.example/f.css";
      @media (min-width: 800px) { .slide { color: red; } }
    CSS

    sanitized = Presentation::Markup.sanitize_css(css)

    assert_not_includes sanitized, "evil.example"
    assert_includes sanitized, "/* keep me */"
    assert_includes sanitized, "@media (min-width: 800px) { .slide { color: red; } }"
    assert_equal Presentation::Style::DEFAULT_CSS, Presentation::Markup.sanitize_css(Presentation::Style::DEFAULT_CSS)
  end
end
