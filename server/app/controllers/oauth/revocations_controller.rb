class OAuth::RevocationsController < ActionController::API
  include MachineEndpoint
  include Tracing

  rate_limit to: 30, within: 1.minute, by: -> { client_network }

  def create
    OAuth::Token.revoke form[:token], client_id: form[:client_id]

    head :ok
  end

  private
    def form = request.request_parameters
end
