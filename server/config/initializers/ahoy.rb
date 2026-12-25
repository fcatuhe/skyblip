require "ipaddr"

class Ahoy::Store < Ahoy::DatabaseStore
  def self.rate_limit_key(ip_address)
    address = IPAddr.new(ip_address.to_s)
    address = address.native if address.ipv4_mapped?
    if address.ipv6? && !address.private? && !address.loopback? && !address.link_local?
      address.mask(56).to_s
    else
      address.to_s
    end
  rescue IPAddr::InvalidAddressError
    ip_address.to_s
  end

  def track_visit(data)
    super(data.except(:ip).merge(place_of(data[:ip])))
    ahoy.send(:set_cookie, "ahoy_visitor", ahoy.visitor_token, Ahoy.visitor_duration)
  end

  def track_event(data)
    if well_formed?(data[:properties])
      super
      Analytics::Visit.compute_later(visit) if visit
    end
  end

  def authenticate(data)
    super
    ahoy.track "sign_in"
    Analytics::Visit::BackfillVisitorSegmentJob.perform_later(ahoy.visitor_token) if ahoy.visitor_token
  end

  private
    def place_of(ip)
      location = Maxmind::GeoliteCityDatabase.lookup(ip) if ip
      if location&.country&.name.present?
        { country: location.country.name, country_code: location.country.iso_code.presence,
          region: location.subdivisions.first&.name.presence, city: location.city.name.presence }
      else
        {}
      end
    end

    def well_formed?(properties)
      case properties
      when nil then true
      when Hash then properties.values_at("page", "controller", :controller).all? { it.nil? || it.is_a?(String) }
      else false
      end
    end
end

Ahoy.user_method = ->(_controller) { Current.user }
Ahoy.server_side_visits = :when_needed
Ahoy.api_only = Rails.env.local?

Ahoy.geocode = false

Ahoy.visitor_duration = Rails.configuration.x.tracker_lifetime

Rails.application.config.to_prepare do
  network = -> { Ahoy::Store.rate_limit_key(request.remote_ip) }
  refusal = -> { head :too_many_requests, retry_after: 1.minute.to_i }

  Ahoy::EventsController.rate_limit to: 120, within: 1.minute, by: network, with: refusal
  Ahoy::VisitsController.rate_limit to: 20, within: 1.minute, by: network, with: refusal
end
