class DeletePresentationTool < PresentationTool
  tool_name "delete_presentation"
  title "Delete a presentation"
  description "Delete a presentation and all of its language editions by id so its share links stop working."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id" }
  }, required: [ "id" ]
  annotations(read_only_hint: false, destructive_hint: true, idempotent_hint: false, open_world_hint: false)

  def self.call(server_context:, id:)
    with_presentation(server_context, id:) do |presentation, actor|
      title = presentation.title
      presentation.actor = actor
      presentation.destroy!
      json(deleted: true, id: presentation.id, title:)
    end
  end
end
