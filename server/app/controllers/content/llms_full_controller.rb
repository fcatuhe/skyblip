class Content::LlmsFullController < ApplicationController
  allow_unauthenticated_access
  skip_before_action :track_ahoy_visit
  skip_after_action :track_action

  def show
    response.headers["X-Robots-Tag"] = "noindex"
    @digest = Content::Page.digest_for(I18n.locale)

    if stale?(etag: [ "llms-full", I18n.locale, @digest ], public: true)
      @pages = Content::Page.read_in(I18n.locale).reject { it.base_slug == "legal-notice" }
    end
  end
end
