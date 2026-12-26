require "ipaddr"

class Briefing::Skypost::MetarsController < Briefing::Skypost::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action
  rate_limit to: 30, within: 1.minute, by: -> { client_network }, with: :rate_limited

  def show
    latitude = parse_coordinate(params[:lat], -90.0..90.0)
    longitude = parse_coordinate(params[:lon], -180.0..180.0)
    if latitude.nil? || longitude.nil?
      render json: { error: "invalid_coordinates" }, status: :bad_request
      return
    end

    report = Skypost::Metar.for_position(latitude:, longitude:)
    if report
      expires_in 10.minutes, public: true
      render json: report.to_h
    else
      render json: { error: "not_found" }, status: :not_found
    end
  rescue Skypost::Metar::Unavailable => error
    Rails.logger.warn(error.message)
    render json: { error: "unavailable" }, status: :service_unavailable
  end

  private
    def client_network
      address = IPAddr.new(request.remote_ip.to_s)
      address = address.native if address.ipv4_mapped?
      (address.ipv6? ? address.mask(56) : address).to_s
    rescue IPAddr::InvalidAddressError
      request.remote_ip
    end

    def rate_limited
      response.set_header("Retry-After", 1.minute.to_i.to_s)
      render json: { error: "rate_limited" }, status: :too_many_requests
    end

    def parse_coordinate(raw, range)
      return nil if raw.blank?

      value = Float(raw, exception: false)
      if value&.finite? && range.cover?(value)
        value
      end
    end
end
