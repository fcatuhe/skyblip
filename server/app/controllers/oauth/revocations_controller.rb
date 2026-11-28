class OAuth::RevocationsController < ActionController::API
  include Tracing

  rate_limit to: 30, within: 1.minute

  def create
    OAuth::Token.revoke form[:token], client_id: form[:client_id]

    head :ok
  end

  private
    def form = request.request_parameters
end
