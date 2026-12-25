require "test_helper"
require_relative "../../test_helpers/analytics_test_helper"

class Admin::McpTest < ActionDispatch::IntegrationTest
  include ConnectingAgents
  include AnalyticsTestHelper

  test "an agent with no token is pointed at the resource metadata, and from there at the authorization server" do
    mcp "tools/list", token: nil

    assert_response :unauthorized
    challenge = response.headers["WWW-Authenticate"]
    assert_includes challenge, %(resource_metadata="https://www.example.com/.well-known/oauth-protected-resource/admin/mcp")

    get URI(challenge[/resource_metadata="([^"]+)"/, 1]).path
    assert_equal "https://www.example.com/admin/mcp", response.parsed_body["resource"]
    assert_equal [ "https://www.example.com" ], response.parsed_body["authorization_servers"]

    get authorization_server_path
    assert_equal true, response.parsed_body["client_id_metadata_document_supported"]
    assert_equal [ "S256" ], response.parsed_body["code_challenge_methods_supported"]
  end

  test "a token granted for the old /mcp address is refused" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    OAuth::Grant.last.update!(resource: "https://www.example.com/mcp")

    mcp "tools/list", token: token

    assert_response :unauthorized
  end

  test "Claude Code, Codex, pi and Claude on the web each connect through their metadata document, to tools that read but one" do
    [ [ CLAUDE_CODE, LOOPBACK ], [ CODEX, LOOPBACK ], [ PI, LOOPBACK ], [ CLAUDE, HOSTED ] ].each do |client_id, redirect_uri|
      mcp "tools/list", token: connect(client_id:, redirect_uri:).fetch("access_token")

      tools = response.parsed_body.dig("result", "tools")
      assert_equal %w[get_insights list_events list_errors resolve_error get_unit get_capture get_analytics list_visitors get_visitor list_outbound_clicks list_presentations get_presentation create_presentation update_presentation delete_presentation get_presentation_style update_presentation_style],
        tools.pluck("name"), client_id
      assert_equal %w[resolve_error create_presentation update_presentation delete_presentation update_presentation_style],
        tools.reject { it.dig("annotations", "readOnlyHint") }.pluck("name")
    end
    assert_equal "tools/list", Event.where(name: "mcp.answered").last.payload["method"]
  end

  test "list_events reads a pilot's journal by support code or device, and logs the read" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    Event.create!(name: "device.noticed", payload: { key: "link_lost" }, context: { device: "go-00012a", browser: "01AZ018Z" }, occurred_at: 2.minutes.ago)
    Event.create!(name: "device.connected", context: { device: "go-00012a", browser: "01AZ018Z" }, occurred_at: 1.minute.ago)
    Event.create!(name: "device.noticed", context: { device: "bravo-3f2a" }, occurred_at: 1.minute.ago)

    lines = call_tool("list_events", { support_code: "01az-018z", name: "device." }, token:).lines.map { JSON.parse(it) }
    assert_equal %w[device.noticed device.connected], lines.pluck("name")
    assert_equal "link_lost", lines.first.dig("payload", "key")

    catalog = call_tool("list_events", { device: "go-00012a" }, token:).lines.map { JSON.parse(it) }
    assert_equal Event::Catalog.names.size, catalog.count { it["event"] }
    assert_equal({ "by_id" => users(:francois).id, "device" => "go-00012a", "limit" => Event::LIMIT },
      Event.where(name: "event.listed").last.payload)
  end

  test "list_events refuses an argument it does not take by name, and logs no error" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")

    text = call_tool("list_events", { name: "device.", days: 7 }, token:)

    assert response.parsed_body.dig("result", "isError")
    assert_match(/days/, text)
    assert_not Event.exists?(name: "error.reported")
  end

  test "list_errors groups what broke, and get_unit reads a unit's record" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    Rails.error.report RuntimeError.new("the challenge expired"), handled: true, source: "activation"

    errors = JSON.parse(call_tool("list_errors", {}, token:))
    assert_equal [ [ "RuntimeError", "the challenge expired", 1, true ] ], errors.map { it.values_at("error", "message", "count", "new") }

    unit = JSON.parse(call_tool("get_unit", { device: units(:bound).slug }, token:)).sole
    assert_equal [ 1, "000001" ], unit.values_at("serial", "address")
    assert_equal [ "active" ], unit["keys"].pluck("status")
    assert_equal [ [ "0.3.0+1300", true, "plus", "attested" ] ], unit["firmware"].map { it.values_at("version", "release", "variant", "source") }

    units(:bound).record_pairing(0x3f2a, source: "read", at: 1.hour.ago)
    units(:bravo).record_pairing(0x3f2a, source: "inferred", at: 2.hours.ago)
    bravo = JSON.parse(call_tool("get_unit", { device: "bravo-3f2a" }, token:)).sole
    assert_equal [ "bravo", nil, [ "read" ] ], [ bravo["product"], bravo["serial"], bravo["firmware"].pluck("source") ]
    assert_equal [ "3F2A", "go-000001", "inferred" ], bravo.values_at("paired_tag", "paired_with", "pairing_source")

    call_tool("get_unit", { device: "go-00ffff" }, token:)
    assert response.parsed_body.dig("result", "isError")
  end

  test "resolve_error takes an error off list_errors, and logs who resolved it" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    Rails.error.report RuntimeError.new("the challenge expired"), handled: true
    fingerprint = JSON.parse(call_tool("list_errors", {}, token:)).sole["fingerprint"]

    resolved = JSON.parse(call_tool("resolve_error", { fingerprint: }, token:))

    assert resolved["resolved_at"]
    assert_equal [], JSON.parse(call_tool("list_errors", {}, token:))
    assert_equal({ "fingerprint" => fingerprint, "by_id" => users(:francois).id }, Event.find_by(name: "error.resolved").payload)

    call_tool("resolve_error", { fingerprint: "ffffffffffffffff" }, token:)
    assert response.parsed_body.dig("result", "isError")
  end

  test "get_capture hands over the gzipped capture as a blob, and logs who downloaded it" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    capture = Capture.create!(device: "go-00012a", profile: "power_run", body: capture_body)

    facts = JSON.parse(call_tool("get_capture", { capture_id: capture.id }, token:))

    assert_equal [ "go-00012a", "power_run", 2, "go-00012a-1785628800.ndjson.gz" ], facts.values_at("device", "profile", "records", "filename")
    resource = response.parsed_body.dig("result", "content", 1, "resource")
    assert_equal [ "application/gzip", "https://www.example.com/admin/captures/#{capture.id}" ], resource.values_at("mimeType", "uri")
    assert_equal capture.body, Base64.strict_decode64(resource["blob"])
    assert_equal({ "by_id" => users(:francois).id, "capture_id" => capture.id, "device" => "go-00012a" },
      Event.find_by!(name: "capture.downloaded").payload)

    call_tool("get_capture", { capture_id: capture.id + 1 }, token:)
    assert response.parsed_body.dig("result", "isError")
  end

  test "get_capture names what the pilot saw on each way of a screen test, the greyed question of an older one included" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    capture = Capture.create!(device: "go-00012a", profile: "screen", scores: { "lilygo" => "black" }, body: capture_body(profile: "screen"))
    capture.update_column :observations, { "lilygo" => { "first" => "grey", "greyed" => "yes", "numbers" => "same" } }

    facts = JSON.parse(call_tool("get_capture", { capture_id: capture.id }, token:))

    assert_equal [ { "lilygo" => "black" }, { "lilygo" => { "first" => "grey", "greyed" => "yes", "numbers" => "same" } } ],
      facts.values_at("scores", "observations")
  end

  test "get_capture gives how long one refresh of each table a screen test loaded took, per temperature and mode" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    capture = Capture.create!(device: "go-00012a", profile: "screen", body: capture_body(profile: "screen", panel_loads: timed_panel_loads))

    facts = JSON.parse(call_tool("get_capture", { capture_id: capture.id }, token:))

    assert_equal({ "mode1" => 3810, "mode2" => 520 }, facts.dig("refresh_times", "-10 C"))
    assert_equal({ "mode1" => 2900, "mode2" => 500 }, facts.dig("refresh_times", "sensed 23.1 C"))
  end

  test "get_insights reads the numbers for the period and the one before" do
    insights = JSON.parse(call_tool("get_insights", { days: 30 }, token: connect(client_id: CLAUDE_CODE).fetch("access_token")))

    assert_equal %w[now before], insights.keys
    assert_includes insights["now"].keys, "stranded"
  end

  test "list_outbound_clicks counts the clicks on each link out, lists each one, and logs the read" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    clear_analytics
    pilot = browse [ [ "/buy", 30 ] ], visitor: "pilot", started_at: 1.day.ago
    click pilot, "https://link.amazon/B00EaKI0W", text: "€68", section: "go"
    click pilot, "https://github.com/fcatuhe/skyblip", page: "/about", after: 5.seconds
    click browse([ [ "/buy", 30 ] ], visitor: "francois", started_at: 1.day.ago, user: users(:francois)), "https://link.amazon/B00EaKI0W"

    links = JSON.parse(call_tool("list_outbound_clicks", { href: "amazon" }, token:))
    assert_equal [ [ "https://link.amazon/B00EaKI0W", "go", "€68", 1, 1 ] ], links.map { it.values_at("href", "section", "text", "clicks", "visitors") }

    clicks = JSON.parse(call_tool("list_outbound_clicks", { each: true, segment: "all" }, token:))
    assert_equal [ [ "pilot", "/buy" ], [ "pilot", "/about" ], [ "francois", "/buy" ] ].sort, clicks.map { it.values_at("visitor_token", "page") }.sort
    assert_equal({ "by_id" => users(:francois).id, "tool" => "list_outbound_clicks", "segment" => "all", "each" => true },
      Event.where(name: "analytics.listed").last.payload)
  end

  test "get_analytics, list_visitors and get_visitor read the overview, the visitors and one visitor's story" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    clear_analytics
    pilot = browse [ [ "/", 20 ], [ "/buy", 40 ] ], visitor: "pilot", started_at: 1.day.ago
    click pilot, "https://link.amazon/B00EaKI0W", text: "€68", section: "go", after: 30.seconds
    browse [ [ "/guides", 10 ] ], visitor: "reader", started_at: 2.days.ago
    browse [ [ "/admin/analytics", 10 ] ], visitor: "francois", started_at: 1.day.ago, user: users(:francois)

    overview = JSON.parse(call_tool("get_analytics", { days: 7 }, token:))
    assert_equal [ 2, 2, 3 ], overview["metrics"].values_at("visitors", "visits", "pageviews")
    assert_equal [ 1, 1 ], overview["series"].pluck("visits")
    assert_equal [ "/", "/buy", "/guides" ], overview.dig("breakdowns", "path").pluck("label").sort
    assert_equal [ "https://link.amazon/B00EaKI0W" ], overview["outbound_links"].pluck("href")

    visitors = JSON.parse(call_tool("list_visitors", { path: "/buy" }, token:))
    assert_equal [ [ "pilot", 2 ] ], visitors["visitors"].map { it.values_at("visitor_token", "views_count") }
    assert_equal false, visitors["more"]

    visitor = JSON.parse(call_tool("get_visitor", { visitor_token: "pilot" }, token:))
    assert_equal [ 1, 2 ], visitor.values_at("visits", "views")
    assert_equal %w[session_start $view $view $click $pagehide session_end], visitor["timeline"].pluck("type")
    assert_equal "to https://link.amazon/B00EaKI0W", visitor["timeline"].find { it["type"] == "$click" }["detail"]
    assert_equal({ "by_id" => users(:francois).id, "tool" => "get_visitor", "visitor_token" => "pilot", "source" => "browser", "page" => 1 },
      Event.where(name: "analytics.listed").last.payload)

    call_tool("get_visitor", { visitor_token: "nobody" }, token:)
    assert response.parsed_body.dig("result", "isError")
    call_tool("get_analytics", { start_on: "last week" }, token:)
    assert response.parsed_body.dig("result", "isError")
    capped = JSON.parse(call_tool("get_analytics", { start_on: "2026-02-10", end_on: "0001-01-01" }, token:))
    assert_equal [ (Date.new(2026, 2, 10) - Analytics::MAX_DAYS).iso8601, "2026-02-10" ], capped["filters"].values_at("start_on", "end_on")
  end

  test "an activation ties the analytics to the unit and to the support code of the briefing that asked" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    clear_analytics
    activate browse([ [ "/briefing/activate", 60 ] ], visitor: "pilot", started_at: 1.day.ago), units(:bound), browser: "5G3GRZ31"
    browse [ [ "/buy", 10 ] ], visitor: "reader", started_at: 1.day.ago

    assert_equal [ 2, 1 ], JSON.parse(call_tool("get_analytics", { days: 7 }, token:))["metrics"].values_at("visitors", "activated_visitors")
    assert_equal [ "pilot" ], JSON.parse(call_tool("list_visitors", { activation: "activated" }, token:))["visitors"].pluck("visitor_token")
    activations = JSON.parse(call_tool("get_visitor", { visitor_token: "pilot" }, token:))["activations"]
    assert_equal [ [ units(:bound).slug, "5G3GRZ31" ] ], activations.map { it.values_at("device", "support_code") }
    assert_equal [ "pilot" ], JSON.parse(call_tool("get_unit", { device: units(:bound).slug }, token:)).sole["activated_by"]
  end

  test "presentation tools create, read, update, translate, delete presentations and manage shared CSS" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")

    style = JSON.parse(call_tool("get_presentation_style", {}, token:))
    assert_includes style["css"], "--blip: #FF4F1F;"

    updated_style = JSON.parse(call_tool("update_presentation_style", { css: "#{style["css"]}\n.slide .partner { color: #236FEA; }" }, token:))
    assert_includes updated_style["css"], ".slide .partner"
    assert_equal({ "by_id" => users(:francois).id }, Event.where(name: "presentation_style.updated").last.payload)

    created = JSON.parse(call_tool("create_presentation", {
      title: "Partner deck",
      locale: "en",
      body: %(<section class="slide title"><h1>Partner</h1></section>),
      css: ".slide h1 { letter-spacing: -0.02em; }"
    }, token:))
    assert_equal "Partner deck", created["title"]
    assert_equal %w[en], created["locales"]
    assert_equal({ "en" => 1 }, created["slides_count"])
    assert_match %r{\Ahttps://skyblip\.eu/presentations/partner-deck\?key=[A-Za-z0-9]+\z}, created.dig("urls", "en")
    assert_equal({ "presentation_id" => created["id"], "title" => "Partner deck", "by_id" => users(:francois).id },
      Event.where(name: "presentation.created").last.payload)

    listed = JSON.parse(call_tool("list_presentations", {}, token:))
    assert_includes listed.pluck("id"), created["id"]

    with_french = nil
    assert_difference -> { Event.where(name: "presentation.updated").count }, 1 do
      with_french = JSON.parse(call_tool("update_presentation", {
        id: created["id"],
        locale: "fr",
        title: "Presentation partenaire",
        body: %(<section class="slide"><h1>Un</h1></section><section class="slide"><h1>Deux</h1></section>)
      }, token:))
    end
    assert_equal %w[en fr], with_french["locales"]
    assert_equal({ "en" => 1, "fr" => 2 }, with_french["slides_count"])
    assert_match %r{\Ahttps://skyblip\.eu/fr/presentations/presentation-partenaire\?key=[A-Za-z0-9]+\z}, with_french.dig("urls", "fr")
    assert_equal({ "presentation_id" => created["id"], "title" => "Partner deck", "by_id" => users(:francois).id },
      Event.where(name: "presentation.updated").last.payload)

    assert_difference -> { Event.where(name: "presentation.updated").count }, 1 do
      call_tool("update_presentation", {
        id: created["id"],
        locale: "fr",
        body: %(<section class="slide"><h1>Un</h1></section><section class="slide"><h1>Deux v2</h1></section>)
      }, token:)
    end

    fetched_fr = JSON.parse(call_tool("get_presentation", { id: created["id"], locale: "fr" }, token:))
    assert_equal [ "fr" ], fetched_fr["translations"].pluck("locale")
    assert_equal ".slide h1 { letter-spacing: -0.02em; }", fetched_fr["css"]

    uri = URI(with_french.dig("urls", "fr"))
    get "#{uri.path}?#{uri.query}"
    assert_response :success
    assert_select "html[lang=fr]"
    assert_select ".deck-stage > section.slide h1", text: "Un"
    assert_includes response.body, ".slide .partner"

    after_remove = JSON.parse(call_tool("update_presentation", { id: created["id"], remove_locale: "fr" }, token:))
    assert_equal %w[en], after_remove["locales"]

    call_tool("update_presentation", { id: created["id"], remove_locale: "en" }, token:)
    assert response.parsed_body.dig("result", "isError")

    call_tool("update_presentation", { id: created["id"] }, token:)
    assert response.parsed_body.dig("result", "isError")

    deleted = JSON.parse(call_tool("delete_presentation", { id: created["id"] }, token:))
    assert_equal({ "deleted" => true, "id" => created["id"], "title" => "Partner deck" }, deleted)
    assert_equal({ "presentation_id" => created["id"], "title" => "Partner deck", "by_id" => users(:francois).id },
      Event.where(name: "presentation.destroyed").last.payload)

    call_tool("get_presentation", { id: created["id"] }, token:)
    assert response.parsed_body.dig("result", "isError")
  end

  test "an agent whose admin was demoted is disconnected for good" do
    token = connect(client_id: CLAUDE_CODE).fetch("access_token")
    users(:francois).update! role: :user
    users(:francois).update! role: :admin

    call_tool("list_events", {}, token:)

    assert_response :unauthorized
    assert_not Event.exists?(name: "event.listed")
  end
end
