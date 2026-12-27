require "ipaddr"

class Briefing::Skypost::CallsignsController < Briefing::Skypost::ApplicationController
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action
  rate_limit to: 60, within: 1.minute, by: -> { client_network }, with: :rate_limited

  HEX_ID = /\A[0-9A-Fa-f]{8}\z/

  def show
    packed_ids = parse_ids(params[:ids])
    if packed_ids.nil?
      render json: { error: "invalid_ids" }, status: :bad_request
      return
    end

    directory = Skypost::IdentityDirectory.current
    if directory
      expires_in 1.hour, public: true
      render json: directory.lookup(packed_ids)
    else
      render json: { error: "unavailable" }, status: :service_unavailable
    end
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

    def parse_ids(raw)
      return nil unless raw.is_a?(String) && raw.present?

      tokens = raw.split(",", -1)
      return nil if tokens.empty? || tokens.size > Skypost::IdentityDirectory::MAX_LOOKUP_IDS
      return nil unless tokens.all? { |token| HEX_ID.match?(token) }

      tokens.map { |token| token.to_i(16) }.uniq
    end
end
