require "test_helper"

class PresentationTest < ActiveSupport::TestCase
  test "generates an unguessable token and counts top-level slides" do
    presentation = Presentation.create!(
      title: "  Quarterly review  ",
      body: %(<section class="slide"><h1>One</h1></section><section><h1>Two</h1></section>)
    )

    assert_equal "Quarterly review", presentation.title
    assert_equal "quarterly-review", presentation.slug
    assert_operator presentation.token.length, :>=, 24
    assert_equal 2, presentation.slides_count
    assert_equal "https://skyblip.eu/presentations/quarterly-review/#{presentation.token}", presentation.share_url
  end

  test "requires a title" do
    presentation = Presentation.new(title: "   ")

    assert_not presentation.valid?
    assert_includes presentation.errors[:title], "can't be blank"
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
    assert_includes sanitized, ".slide { color: red; }"
  end
end
