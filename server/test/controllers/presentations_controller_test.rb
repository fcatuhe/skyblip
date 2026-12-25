require "test_helper"

class PresentationsControllerTest < ActionDispatch::IntegrationTest
  test "serves a shared presentation without authentication, uncrawled, with safe CSP and sanitized HTML" do
    presentation = presentations(:safesky)
    presentation.update!(
      body: %(<section class="slide" style="color: #0A1220" onclick="alert(1)"><script>alert(1)</script><h1>Hello</h1></section>)
    )

    get presentation_path(presentation.slug, presentation.token)

    assert_response :success
    assert_equal "noindex, nofollow, noarchive", response.headers["X-Robots-Tag"]
    assert_equal "no-referrer", response.headers["Referrer-Policy"]
    assert_equal "private, no-store", response.headers["Cache-Control"]
    assert_select "meta[name=robots][content='noindex, nofollow']"
    assert_select "meta[name=referrer][content='no-referrer']"
    assert_select ".deck-stage > section.slide h1", text: "Hello"
    assert_select ".deck-overlay .deck-counter"
    assert_not_includes response.body, "<script>alert(1)</script>"
    assert_not_includes response.body, "onclick="
    assert_includes response.body, "--blip: #FF4F1F;"
    assert_includes response.body, ".slide .custom-accent"

    csp = response.headers["Content-Security-Policy"]
    style_directive = csp.split(";").map(&:strip).find { it.start_with?("style-src ") }
    script_directive = csp.split(";").map(&:strip).find { it.start_with?("script-src ") }
    assert_includes style_directive, "'unsafe-inline'"
    assert_not_includes style_directive, "'nonce-"
    assert_not_includes script_directive, "'unsafe-inline'"
    assert_includes script_directive, "'nonce-"
  end

  test "identifies a presentation solely by its token even if the URL name changes" do
    presentation = presentations(:safesky)

    get presentation_path("old-deck-name", presentation.token)

    assert_response :success
    assert_select "title", text: presentation.title
  end

  test "prevents split style-close sequences in CSS from injecting HTML elements" do
    presentation = presentations(:safesky)
    presentation.update!(
      css: %(</sty</stylele><meta http-equiv="refresh" content="0;url=https://evil.example">),
      body: %(<section class="slide"><style></sty</stylele><form action="https://evil.example"></form></style><h1>Safe</h1></section>)
    )

    get presentation_path(presentation.slug, presentation.token)

    assert_response :success
    assert_select "meta[http-equiv=refresh]", count: 0
    assert_select "form", count: 0
    assert_select ".deck-stage > section.slide h1", text: "Safe"
  end

  test "renders a fallback slide when a presentation has no slides yet" do
    presentation = Presentation.create!(title: "Draft deck")

    get presentation_path(presentation.slug, presentation.token)

    assert_response :success
    assert_select ".deck-stage > section.slide h1", text: "Draft deck"
    assert_select ".deck-stage > section.slide", text: /No slides yet/
  end

  test "refuses access with a message when the token is missing or invalid" do
    [ "/presentations", "/presentations/safesky-partnership", "/presentations/safesky-partnership/wrong-token" ].each do |path|
      get path

      assert_response :forbidden
      assert_equal "noindex, nofollow, noarchive", response.headers["X-Robots-Tag"]
      assert_select ".deck-forbidden h1", text: "This presentation requires a full share link"
      assert_select ".deck-forbidden", text: /access token is missing or invalid/
    end
  end
end
