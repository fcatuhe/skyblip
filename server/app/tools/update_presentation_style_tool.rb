class UpdatePresentationStyleTool < ApplicationTool
  tool_name "update_presentation_style"
  title "Update shared presentation CSS"
  description "Replace the shared CSS applied to all skyBlip presentations. Changes take effect immediately on every presentation."
  input_schema properties: {
    css: { type: "string", description: "The full shared CSS stylesheet for all presentations" }
  }, required: [ "css" ]
  annotations(read_only_hint: false, destructive_hint: false, idempotent_hint: true, open_world_hint: false)

  def self.call(server_context:, css:)
    if (actor = admin(server_context))
      style = Presentation::Style.current
      style.actor = actor
      style.update!(css:)
      json style.to_h
    else
      admins_only
    end
  end
end
