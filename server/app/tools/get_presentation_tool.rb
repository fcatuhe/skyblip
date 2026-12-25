class GetPresentationTool < ApplicationTool
  tool_name "get_presentation"
  title "Get a presentation"
  description "Read a presentation by id, including its access key, per-presentation CSS, enabled languages, uncrawled share URLs and localized HTML slides. " \
              "Pass locale to read a single language edition, or omit it to read all enabled languages."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id, as list_presentations or create_presentation gives it" },
    locale: { type: "string", enum: I18n.available_locales.map(&:to_s), description: "Optional language code to read only that translation" }
  }, required: [ "id" ]
  annotations(**READING)

  def self.call(server_context:, id:, locale: nil)
    if admin(server_context)
      if (presentation = Presentation.includes(:translations).find_by(id:))
        if locale && !presentation.translation_for(locale)
          refused "Presentation #{id} has no #{locale} translation (enabled: #{presentation.locales.join(', ')})"
        else
          json presentation.to_h(locale:)
        end
      else
        refused "No presentation has id #{id}"
      end
    else
      admins_only
    end
  end
end
