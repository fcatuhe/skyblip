class GetPresentationTool < ApplicationTool
  tool_name "get_presentation"
  title "Get a presentation"
  description "Read a presentation by id, including its title, uncrawled share URL, slide count, HTML body and per-presentation CSS."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id, as list_presentations or create_presentation gives it" }
  }, required: [ "id" ]
  annotations(**READING)

  def self.call(server_context:, id:)
    if admin(server_context)
      if (presentation = Presentation.find_by(id:))
        json presentation.to_h
      else
        refused "No presentation has id #{id}"
      end
    else
      admins_only
    end
  end
end
