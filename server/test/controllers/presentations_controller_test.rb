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
    assert_select "body[data-controller=journal]"
    assert_select "meta[name=robots][content='noindex, nofollow']"
    assert_select "meta[name=referrer][content='no-referrer']"
    assert_select "meta[name=turbo-root][content='/presentations']"
    assert_select "link[rel=stylesheet][data-turbo-track=reload]"
    assert_select "head style[data-turbo-track=dynamic]", count: 2
    assert_select ".deck-stage > section.slide h1", text: "Hello"
    assert_select ".deck-overlay .deck-counter"
    assert_select ".deck-locale-switcher a[href=?]", "/presentations/partenariat-safesky?key=#{presentation.token}"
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

  test "resolves language from cookie, browser language, slug match, then default, while preview pins a locale" do
    presentation = presentations(:safesky)

    get presentation_path(slug: "partenariat-safesky", key: presentation.token)
    assert_response :success
    assert_select "html[lang=fr]"
    assert_select "title", text: "Partenariat SafeSky"
    assert_select ".deck-viewport[data-presentation-path-value='/presentations/partenariat-safesky']"
    assert_select ".deck-viewport[data-presentation-canonical-url-value=?]", "/presentations/partenariat-safesky?key=#{presentation.token}"
    assert_select ".deck-locale-switcher a[href=?]", "/presentations/safesky-partnership?key=#{presentation.token}"
    assert_not_includes response.body, "locale=fr"

    get presentation_path(slug: "safesky-partnership", key: presentation.token),
      headers: { "Accept-Language" => "fr-FR,fr;q=0.9" }
    assert_response :success
    assert_select "html[lang=fr]"
    assert_select "title", text: "Partenariat SafeSky"

    cookies[:locale] = "en"
    get presentation_path(slug: "partenariat-safesky", key: presentation.token),
      headers: { "Accept-Language" => "fr-FR,fr;q=0.9" }
    assert_response :success
    assert_select "html[lang=en]"
    assert_select "title", text: "SafeSky partnership"

    get presentation_path(slug: "partenariat-safesky", key: presentation.token, preview: "fr")
    assert_response :success
    assert_select "html[lang=fr]"
    assert_select "body[data-controller=journal]", count: 0
  end

  test "records server analytics without storing the access key and skips tracking on preview" do
    presentation = presentations(:safesky)
    browser = "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15"
    Ahoy.api_only = false

    assert_difference -> { Ahoy::Event.where(name: "presentations#show").count }, 1 do
      get presentation_path(slug: "safesky-partnership", key: presentation.token), headers: { "User-Agent" => browser }
    end
    assert_response :success

    visit = Ahoy::Visit.last
    event = Ahoy::Event.where(name: "presentations#show").last
    assert_not_includes visit.landing_page.to_s, presentation.token
    assert_not_includes event.properties.to_json, presentation.token
    assert_equal({ "controller" => "presentations", "action" => "show", "presentation_id" => presentation.id, "locale" => "en", "slug" => "safesky-partnership" },
      event.properties)

    assert_no_difference -> { Ahoy::Event.where(name: "presentations#show").count } do
      get presentation_path(slug: "safesky-partnership", key: presentation.token, preview: "en"), headers: { "User-Agent" => browser }
    end
    assert_response :success
  ensure
    Ahoy.api_only = true
  end

  test "prevents split style-close sequences in CSS from injecting HTML elements" do
    presentation = presentations(:safesky)
    en = presentation.translation_for(:en)
    presentation.update!(css: %(</sty</stylele><meta http-equiv="refresh" content="0;url=https://evil.example"> @\\69 mport url("https://evil.example/a.css");))
    en.update!(body: %(<section class="slide" data-controller="journal"><style></sty</stylele><form action="https://evil.example"></form></style><svg><a href="#"><animate attributeName="href" to="javascript:alert(1)" /></a></svg><h1>Safe</h1></section>))

    get presentation_path(slug: en.slug, key: presentation.token)

    assert_response :success
    assert_select "meta[http-equiv=refresh]", count: 0
    assert_select "form", count: 0
    assert_select "animate", count: 0
    assert_select ".deck-stage [data-controller]", count: 0
    assert_not_includes response.body, "evil.example/a.css"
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

  test "refuses access with a message and logs presentation.access_refused without the key" do
    [
      [ "/presentations", "missing_key" ],
      [ "/presentations/safesky-partnership", "missing_key" ],
      [ "/presentations/safesky-partnership?key=wrong-key", "invalid_key" ]
    ].each do |path, reason|
      assert_difference -> { Event.where(name: "presentation.access_refused").count }, 1 do
        get path
      end

      assert_response :forbidden
      assert_equal "noindex, nofollow, noarchive", response.headers["X-Robots-Tag"]
      assert_select "meta[name=turbo-root][content='/presentations']"
      assert_select "link[rel=stylesheet][data-turbo-track=reload]"
      assert_select ".deck-forbidden h1", text: "This presentation requires a full share link"
      assert_select ".deck-forbidden", text: /access key is missing or invalid/

      event = Event.where(name: "presentation.access_refused").last
      assert_equal({ "path" => path.split("?").first, "reason" => reason }, event.payload)
      assert_not_includes event.payload.to_json, "wrong-key"
    end
  end

  test "rejects nested hash or array key params as forbidden and ignores non-locale preview params" do
    presentation = presentations(:safesky)
    en = presentation.translation_for(:en)

    get "/presentations/#{en.slug}?key[a]=1"
    assert_response :forbidden

    get "/presentations/#{en.slug}?key[]=wrong&key[]=#{presentation.token}"
    assert_response :forbidden

    get "/presentations/#{en.slug}?key=#{presentation.token}&preview[a]=1"
    assert_response :success
    assert_select ".deck-viewport[data-presentation-preview-value='false']"
  end

  test "caps the refused event path length" do
    long_slug = "a" * 400

    assert_difference -> { Event.where(name: "presentation.access_refused").count }, 1 do
      get "/presentations/#{long_slug}"
    end

    assert_response :forbidden
    event = Event.where(name: "presentation.access_refused").last
    assert_equal 300, event.payload["path"].length
  end

  test "rate limits presentation lookups to 30 a minute and stops logging refusals once limited" do
    30.times do
      get "/presentations/safesky-partnership?key=wrong-key"
      assert_response :forbidden
    end

    assert_no_difference -> { Event.where(name: "presentation.access_refused").count } do
      get "/presentations/safesky-partnership?key=wrong-key"
    end

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
  end
end
