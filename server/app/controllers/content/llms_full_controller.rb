class Content::LlmsFullController < ApplicationController
  include MachineEndpoint

  allow_unauthenticated_access
  rate_limit to: 30, within: 1.minute, by: -> { client_network }, with: -> { head :too_many_requests, retry_after: 1.minute.to_i }

  def show
    response.headers["X-Robots-Tag"] = "noindex"
    expires_in 1.hour, public: true
    @digest = Content::Page.digest_for(I18n.locale)

    if stale?(etag: [ "llms-full", I18n.locale, @digest ], public: true)
      @pages = Content::Page.read_in(I18n.locale).reject { it.base_slug == "legal-notice" }
    end
  end
end
