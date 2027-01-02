require "ipaddr"

module MachineEndpoint
  extend ActiveSupport::Concern

  included do
    skip_before_action :track_ahoy_visit
    skip_after_action :track_action, raise: false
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
end
