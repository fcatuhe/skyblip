class Content::ChangelogsController < ApplicationController
  allow_unauthenticated_access

  def show
    @changelog = Content::Changelog.new(locale: I18n.locale)
    @alternate_paths = Content::Changelog.alternates
  end
end
