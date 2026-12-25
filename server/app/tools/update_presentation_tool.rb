class UpdatePresentationTool < ApplicationTool
  tool_name "update_presentation"
  title "Update a presentation"
  description "Edit an existing presentation's title, slides HTML body or per-presentation CSS. " \
              "Only fields you pass are updated. Each slide in body is a 1920x1080 <section class=\"slide\">...</section> in pure HTML and inline SVG with no scripts and no slide numbers on the slide."
  input_schema properties: {
    id: { type: "integer", description: "The presentation's id" },
    title: { type: "string", description: "New title" },
    body: { type: "string", description: "New slides HTML body" },
    css: { type: "string", description: "New per-presentation CSS" }
  }, required: [ "id" ]
  annotations(read_only_hint: false, destructive_hint: false, idempotent_hint: true, open_world_hint: false)

  def self.call(server_context:, id:, title: nil, body: nil, css: nil)
    if (actor = admin(server_context))
      if (presentation = Presentation.find_by(id:))
        attributes = { title:, body:, css: }.compact
        if attributes.empty?
          refused "Pass at least one of title, body or css to update"
        else
          presentation.actor = actor
          if presentation.update(attributes)
            json presentation.to_h
          else
            refused presentation.errors.full_messages.to_sentence
          end
        end
      else
        refused "No presentation has id #{id}"
      end
    else
      admins_only
    end
  end
end
