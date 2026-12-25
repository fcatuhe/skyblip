class UpdatePresentationTool < ApplicationTool
  tool_name "update_presentation"
  title "Update a presentation"
  description "Edit a presentation's per-deck CSS, update or add a language edition (from skyBlip's website languages), or remove a language edition. " \
              "Pass locale with title and body to add a new language or edit an existing one. Only fields you pass are updated. " \
              "Each slide in body is a 1920x1080 <section class=\"slide\">...</section> in pure HTML and inline SVG with no scripts and no slide numbers on the slide."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id" },
    locale: { type: "string", enum: I18n.available_locales.map(&:to_s), description: "Language edition to edit or add (defaults to the presentation's default language when title or body is passed)" },
    title: { type: "string", description: "Localized title for locale" },
    body: { type: "string", description: "Localized slides HTML body for locale" },
    css: { type: "string", description: "Per-presentation CSS shared across all languages" },
    remove_locale: { type: "string", enum: I18n.available_locales.map(&:to_s), description: "Language code to remove from this presentation (cannot remove the last remaining language)" }
  }, required: [ "id" ]
  annotations(read_only_hint: false, destructive_hint: false, idempotent_hint: true, open_world_hint: false)

  def self.call(server_context:, id:, locale: nil, title: nil, body: nil, css: nil, remove_locale: nil)
    if (actor = admin(server_context))
      if (presentation = Presentation.includes(:translations).find_by(id:))
        if title.nil? && body.nil? && css.nil? && remove_locale.nil?
          refused "Pass at least one of title, body, css or remove_locale to update"
        else
          apply_changes(presentation, actor:, locale:, title:, body:, css:, remove_locale:)
        end
      else
        refused "No presentation has id #{id}"
      end
    else
      admins_only
    end
  end

  class << self
    private
      def apply_changes(presentation, actor:, locale:, title:, body:, css:, remove_locale:)
        error = nil
        Presentation.transaction do
          presentation.actor = actor
          error = update_translation(presentation, locale:, title:, body:) if !title.nil? || !body.nil?
          error ||= remove_translation(presentation, remove_locale) if remove_locale
          if error.nil? && !css.nil? && !presentation.update(css:)
            error = presentation.errors.full_messages.to_sentence
          end
          raise ActiveRecord::Rollback if error
        end

        if error
          refused error
        else
          if css.nil?
            Rails.event.notify "presentation.updated", presentation_id: presentation.id, title: presentation.reload.title, by_id: actor.id
          end
          json presentation.reload.to_h
        end
      end

      def update_translation(presentation, locale:, title:, body:)
        target_locale = (locale || presentation.default_locale).to_s
        translation = presentation.translation_for(target_locale) || presentation.translations.build(locale: target_locale)
        translation.assign_attributes({ title:, body: }.compact)
        return nil if translation.save

        translation.errors.full_messages.to_sentence
      end

      def remove_translation(presentation, locale)
        translation = presentation.translation_for(locale)
        if translation.nil?
          "Presentation #{presentation.id} has no #{locale} translation"
        elsif !translation.destroy
          translation.errors.full_messages.to_sentence
        end
      end
  end
end
