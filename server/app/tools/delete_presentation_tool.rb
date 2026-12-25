class DeletePresentationTool < ApplicationTool
  tool_name "delete_presentation"
  title "Delete a presentation"
  description "Delete a presentation and all of its language editions by id so its share links stop working."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id" }
  }, required: [ "id" ]
  annotations(read_only_hint: false, destructive_hint: true, idempotent_hint: false, open_world_hint: false)

  def self.call(server_context:, id:)
    if (actor = admin(server_context))
      if (presentation = Presentation.includes(:translations).find_by(id:))
        title = presentation.title
        presentation.actor = actor
        presentation.destroy!
        json(deleted: true, id: presentation.id, title:)
      else
        refused "No presentation has id #{id}"
      end
    else
      admins_only
    end
  end
end
