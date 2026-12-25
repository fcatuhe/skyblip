class Ahoy::Store < Ahoy::DatabaseStore
  SCRUBBED_URL_KEYS = %w[url href page].freeze

  def track_visit(data)
    scrubbed = data.except(:ip).merge(place_of(data[:ip]))
    scrubbed[:landing_page] = scrub_key_from_url(scrubbed[:landing_page]) if scrubbed[:landing_page]
    scrubbed[:referrer] = scrub_key_from_url(scrubbed[:referrer]) if scrubbed[:referrer]
    super(scrubbed)
    ahoy.send(:set_cookie, "ahoy_visitor", ahoy.visitor_token, Ahoy.visitor_duration)
  end

  def track_event(data)
    if well_formed?(data[:properties])
      super(data.merge(properties: scrub_properties(data[:properties])))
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

    def scrub_properties(properties)
      return properties unless properties.is_a?(Hash)

      properties.each_with_object({}) do |(key, value), cleaned|
        name = key.to_s
        next if name == "key"

        cleaned[key] = SCRUBBED_URL_KEYS.include?(name) ? scrub_key_from_url(value) : value
      end
    end

    def scrub_key_from_url(value)
      return value unless value.is_a?(String) && value.include?("?")

      uri = URI.parse(value)
      return value if uri.query.blank?

      params = URI.decode_www_form(uri.query).reject { |name, _| name == "key" }
      uri.query = params.any? ? URI.encode_www_form(params) : nil
      uri.to_s
    rescue URI::InvalidURIError, ArgumentError
      value.sub(/([?&])key=[^&#]*(&?)/) { $1 == "?" && $2 == "&" ? "?" : ($1 == "&" && $2 == "&" ? "&" : "") }
    end
end

Ahoy.user_method = ->(_controller) { Current.user }
Ahoy.server_side_visits = :when_needed
Ahoy.api_only = Rails.env.local?

Ahoy.geocode = false

Ahoy.visitor_duration = Rails.configuration.x.tracker_lifetime

Rails.application.config.to_prepare do
  Ahoy::BaseController.rate_limit to: 120, within: 1.minute, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }
end
