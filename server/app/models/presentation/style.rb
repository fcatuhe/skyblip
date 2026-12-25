class Presentation::Style < ApplicationRecord
  DEFAULT_CSS = File.read(File.expand_path("style/default.css", __dir__)).freeze

  attr_accessor :actor

  after_update_commit -> { Rails.event.notify "presentation_style.updated", by_id: actor_id }

  def self.current
    order(:id).first_or_create! { it.css = DEFAULT_CSS }
  end

  def sanitized_css = Presentation::Markup.sanitize_css(css)

  def to_h
    {
      css:,
      updated_at: updated_at.utc.iso8601
    }
  end

  private
    def actor_id = actor&.id || Current.user&.id
end
