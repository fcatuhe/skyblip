class Briefing::Skypost::CallsignsController < Briefing::ApplicationController
  include MachineEndpoint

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
      Skypost::RefreshNotTrackedListJob.enqueue_if_needed
      render json: { error: "unavailable" }, status: :service_unavailable
    end
  end

  private
    def parse_ids(raw)
      return nil unless raw.is_a?(String) && raw.present?

      tokens = raw.split(",", -1)
      return nil if tokens.empty? || tokens.size > Skypost::IdentityDirectory::MAX_LOOKUP_IDS
      return nil unless tokens.all? { |token| HEX_ID.match?(token) }

      tokens.map { |token| token.to_i(16) }.uniq
    end
end
