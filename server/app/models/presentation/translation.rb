class Presentation::Translation < ApplicationRecord
  belongs_to :presentation, inverse_of: :translations, touch: true

  validates :locale, presence: true,
    inclusion: { in: ->(_) { I18n.available_locales.map(&:to_s) } },
    uniqueness: { scope: :presentation_id }
  validates :title, presence: true

  normalizes :title, with: -> { it.strip }
  normalizes :locale, with: -> { it.strip.downcase }

  before_destroy :prevent_destroying_last_translation

  def locale_parameter
    locale.to_sym == I18n.default_locale ? nil : locale
  end

  def slug
    title.to_s.parameterize.presence || "deck"
  end

  def slides_count = Presentation::Markup.slides_count(body)

  def sanitized_body = Presentation::Markup.sanitize_html(body)

  def share_path
    prefix = locale_parameter ? "/#{locale_parameter}" : ""
    "#{prefix}/presentations/#{slug}?key=#{presentation.token}"
  end

  def share_url = Content.canonical_url(share_path)

  def to_h
    {
      locale:,
      title:,
      slug:,
      url: share_url,
      slides_count:,
      body:,
      updated_at: updated_at.utc.iso8601
    }
  end

  private
    def prevent_destroying_last_translation
      return if destroyed_by_association
      return if presentation.translations.where.not(id:).exists?

      errors.add(:base, "A presentation must keep at least one language")
      throw :abort
    end
end
