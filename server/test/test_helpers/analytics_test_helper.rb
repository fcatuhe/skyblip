module AnalyticsTestHelper
  def clear_analytics
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Analytics::Visit.delete_all
  end

  def create_visit(token, visitor_token, started_at: Time.zone.parse("2026-01-15 10:00:00"), **attrs)
    Ahoy::Visit.create!(visit_token: token, visitor_token:, started_at:, **attrs)
  end

  def create_pageview(visit, path, offset:)
    create_event(visit, "$view", offset:, properties: { "page" => path })
  end

  def create_event(visit, name, offset:, properties: {})
    Ahoy::Event.create!(name:, time: visit.started_at + offset, visit_id: visit.id, properties:)
  end

  def compute_all
    Ahoy::Visit.find_each { Analytics::Visit.compute_now(it) }
  end

  def browse(views, visitor:, started_at:, user: nil, referring_domain: nil, device_type: "Desktop")
    visit = Ahoy::Visit.create!(visit_token: SecureRandom.uuid, visitor_token: visitor, started_at:, user:,
                                referring_domain:, device_type:)
    time = started_at

    views.each do |path, seconds|
      Ahoy::Event.create!(name: "$view", visit_id: visit.id, time:, properties: { "page" => path })
      time += seconds.seconds
    end
    Ahoy::Event.create!(name: "$pagehide", visit_id: visit.id, time:, properties: {})

    Analytics::Visit.compute_now(visit)
    visit
  end

  def activate(visit, unit, browser:, after: 1.minute)
    Ahoy::Event.create!(name: "unit_activated", visit_id: visit.id, time: visit.started_at + after,
                        properties: { "unit_id" => unit.id, "device" => unit.slug, "browser" => browser })
  end

  def click(visit, href, text: nil, section: nil, page: "/buy", after: 1.second)
    Ahoy::Event.create!(name: "$click", visit_id: visit.id, time: visit.started_at + after,
                        properties: { "tag" => "a", "page" => page, "section" => section, "text" => text, "href" => href }.compact)
  end
end
