require "test_helper"

class PresentationsControllerTest < ActionDispatch::IntegrationTest
  test "serves a shared presentation without authentication, uncrawled, with safe CSP and sanitized HTML" do
    presentation = presentations(:safesky)
    en = presentation.translation_for(:en)
    en.update!(
      body: %(<section class="slide" style="color: #0A1220" onclick="alert(1)"><script>alert(1)</script><h1>Hello</h1></section>)
    )

    get presentation_path(slug: en.slug, key: presentation.token)

    assert_response :success
    assert_equal "noindex, nofollow, noarchive", response.headers["X-Robots-Tag"]
    assert_equal "no-referrer", response.headers["Referrer-Policy"]
    assert_equal "private, no-store", response.headers["Cache-Control"]
    assert_select "html[lang=en]"
    assert_select "meta[name=robots][content='noindex, nofollow']"
    assert_select "meta[name=referrer][content='no-referrer']"
    assert_select ".deck-stage > section.slide h1", text: "Hello"
    assert_select ".deck-overlay .deck-counter"
    assert_select ".deck-locale-switcher a[href=?]", "/fr/presentations/partenariat-safesky?key=#{presentation.token}"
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

  test "serves localized editions and identifies a presentation solely by its key even if the URL slug changes" do
    presentation = presentations(:safesky)

    get presentation_path(slug: "old-deck-name", locale: :fr, key: presentation.token)

    assert_response :success
    assert_select "html[lang=fr]"
    assert_select "title", text: "Partenariat SafeSky"
  end

  test "falls back using cookie, browser language, then default when the requested locale is not enabled on the deck" do
    presentation = presentations(:safesky)

    get presentation_path(slug: "safesky-partnership", locale: :de, key: presentation.token),
      headers: { "Accept-Language" => "fr-FR,fr;q=0.9" }
    assert_redirected_to "/fr/presentations/partenariat-safesky?key=#{presentation.token}"

    cookies[:locale] = "fr"
    get presentation_path(slug: "safesky-partnership", locale: :de, key: presentation.token),
      headers: { "Accept-Language" => "en-US,en;q=0.9" }
    assert_redirected_to "/fr/presentations/partenariat-safesky?key=#{presentation.token}"

    cookies[:locale] = "de"
    get presentation_path(slug: "safesky-partnership", locale: :de, key: presentation.token),
      headers: { "Accept-Language" => "de-DE,de;q=0.9" }
    assert_redirected_to "/presentations/safesky-partnership?key=#{presentation.token}"
  end

  test "prevents split style-close sequences in CSS from injecting HTML elements" do
    presentation = presentations(:safesky)
    en = presentation.translation_for(:en)
    presentation.update!(css: %(</sty</stylele><meta http-equiv="refresh" content="0;url=https://evil.example">))
    en.update!(body: %(<section class="slide"><style></sty</stylele><form action="https://evil.example"></form></style><h1>Safe</h1></section>))

    get presentation_path(slug: en.slug, key: presentation.token)

    assert_response :success
    assert_select "meta[http-equiv=refresh]", count: 0
    assert_select "form", count: 0
    assert_select ".deck-stage > section.slide h1", text: "Safe"
  end

  test "renders a fallback slide when a presentation has no slides yet" do
    presentation = Presentation.new
    presentation.translations.build(locale: "en", title: "Draft deck")
    presentation.save!

    get presentation_path(slug: "draft-deck", key: presentation.token)

    assert_response :success
    assert_select ".deck-stage > section.slide h1", text: "Draft deck"
    assert_select ".deck-stage > section.slide", text: /No slides yet/
    assert_select ".deck-locale-switcher", count: 0
  end

  test "refuses access with a message when the key is missing or invalid" do
    [
      "/presentations",
      "/presentations/safesky-partnership",
      "/fr/presentations/partenariat-safesky",
      "/presentations/safesky-partnership?key=wrong-key"
    ].each do |path|
      get path

      assert_response :forbidden
      assert_equal "noindex, nofollow, noarchive", response.headers["X-Robots-Tag"]
      assert_select ".deck-forbidden h1", text: "This presentation requires a full share link"
      assert_select ".deck-forbidden", text: /access token is missing or invalid/
    end
  end
end
