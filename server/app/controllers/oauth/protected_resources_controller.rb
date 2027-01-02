class OAuth::ProtectedResourcesController < ActionController::API
  include MachineEndpoint
  include Tracing

  rate_limit to: 60, within: 1.minute, by: -> { client_network }, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }

  def show
    render json: OAuth.protected_resource
  end
end
