class Releases::AssetsController < ApplicationController
  skip_forgery_protection
  allow_unauthenticated_access
  rate_limit to: 30, within: 1.minute, unless: -> { params[:release_tag] == Release::LOCAL_TAG }, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    bytes = Release.download(params[:release_tag], params[:file])
    if params[:release_tag] == Release::LOCAL_TAG
      expires_now
    else
      expires_in 1.year, public: true, immutable: true
    end
    send_data bytes, type: content_type, disposition: "inline"
  rescue Release::NotFound
    head :not_found
  rescue Release::Unavailable => error
    Rails.logger.warn(error.message)
    head :bad_gateway
  end

  private
    def content_type
      case File.extname(params[:file])
      when ".wasm" then "application/wasm"
      when ".js" then "text/javascript"
      when ".json" then "application/json"
      else "application/octet-stream"
      end
    end
end
