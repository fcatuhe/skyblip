class Presentation < ApplicationRecord
  has_secure_token

  attr_accessor :actor

  validates :title, presence: true
  validates :token, presence: true, uniqueness: true

  normalizes :title, with: -> { it.strip }

  after_create_commit -> { Rails.event.notify "presentation.created", presentation_id: id, title:, by_id: actor_id }
  after_update_commit -> { Rails.event.notify "presentation.updated", presentation_id: id, title:, by_id: actor_id }
  after_destroy_commit -> { Rails.event.notify "presentation.destroyed", presentation_id: id, title:, by_id: actor_id }

  def slug = title.to_s.parameterize.presence || "deck"

  def slides_count = Presentation::Markup.slides_count(body)

  def sanitized_body = Presentation::Markup.sanitize_html(body)

  def sanitized_css = Presentation::Markup.sanitize_css(css)

  def share_path = "/presentations/#{slug}/#{token}"

  def share_url = Content.canonical_url(share_path)

  def to_summary_h
    {
      id:,
      title:,
      url: share_url,
      slides_count:,
      created_at: created_at.utc.iso8601,
      updated_at: updated_at.utc.iso8601
    }
  end

  def to_h
    to_summary_h.merge(token:, body:, css:)
  end

  private
    def actor_id = actor&.id || Current.user&.id
end
