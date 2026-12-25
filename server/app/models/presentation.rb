class Presentation < ApplicationRecord
  has_secure_token

  has_many :translations, class_name: "Presentation::Translation", dependent: :destroy, inverse_of: :presentation
  accepts_nested_attributes_for :translations, allow_destroy: true

  attr_accessor :actor

  validates :token, presence: true, uniqueness: true
  validate :must_have_at_least_one_translation

  before_destroy :remember_title, prepend: true
  after_create_commit -> { Rails.event.notify "presentation.created", presentation_id: id, title:, by_id: actor_id }
  after_update_commit -> { Rails.event.notify "presentation.updated", presentation_id: id, title:, by_id: actor_id }
  after_destroy_commit -> { Rails.event.notify "presentation.destroyed", presentation_id: id, title: @destroyed_title || title, by_id: actor_id }

  def locales
    ordered_translations.map(&:locale)
  end

  def available_new_locales
    I18n.available_locales.map(&:to_s) - locales
  end

  def ordered_translations
    order = I18n.available_locales.map(&:to_s)
    translations.reject(&:marked_for_destruction?).sort_by { order.index(it.locale) || order.size }
  end

  def translation_for(locale)
    code = locale.to_s
    translations.detect { !it.marked_for_destruction? && it.locale == code }
  end

  def default_translation
    translation_for(I18n.default_locale) || ordered_translations.first
  end

  def default_locale
    default_translation&.locale || I18n.default_locale.to_s
  end

  def title
    default_translation&.title || ""
  end

  def sanitized_css = Presentation::Markup.sanitize_css(css)

  def urls
    ordered_translations.each_with_object({}) { |translation, map| map[translation.locale] = translation.share_url }
  end

  def to_summary_h
    {
      id:,
      title:,
      locales:,
      urls:,
      slides_count: ordered_translations.each_with_object({}) { |translation, map| map[translation.locale] = translation.slides_count },
      created_at: created_at.utc.iso8601,
      updated_at: updated_at.utc.iso8601
    }
  end

  def to_h(locale: nil)
    selected = locale ? [ translation_for(locale) ].compact : ordered_translations
    to_summary_h.merge(
      key: token,
      css:,
      translations: selected.map(&:to_h)
    )
  end

  private
    def actor_id = actor&.id || Current.user&.id

    def remember_title
      @destroyed_title = title
    end

    def must_have_at_least_one_translation
      errors.add(:base, "Add at least one language") if ordered_translations.empty?
    end
end
