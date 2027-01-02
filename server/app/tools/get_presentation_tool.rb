class GetPresentationTool < PresentationTool
  tool_name "get_presentation"
  title "Get a presentation"
  description "Read a presentation by id, including its access key, per-presentation CSS, enabled languages, uncrawled share URLs and localized HTML slides. " \
              "Pass locale to read a single language edition, or omit it to read all enabled languages."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id, as list_presentations or create_presentation gives it" },
    locale: locale_schema("Optional language code to read only that translation")
  }, required: [ "id" ]
  annotations(**READING)

  def self.call(server_context:, id:, locale: nil)
    with_presentation(server_context, id:) do |presentation|
      if locale && !presentation.translation_for(locale)
        refused "Presentation #{id} has no #{locale} translation (enabled: #{presentation.locales.join(', ')})"
      else
        json presentation.to_h(locale:)
      end
    end
  end
end
