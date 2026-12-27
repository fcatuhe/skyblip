class Briefing::Skypost::MetarsController < Briefing::ApplicationController
  include MachineEndpoint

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
    def parse_coordinate(raw, range)
      return nil if raw.blank?

      value = Float(raw, exception: false)
      if value&.finite? && range.cover?(value)
        value
      end
    end
end
