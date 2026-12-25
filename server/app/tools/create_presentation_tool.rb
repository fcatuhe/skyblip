class CreatePresentationTool < ApplicationTool
  tool_name "create_presentation"
  title "Create a presentation"
  description "Create a new presentation and return its id and uncrawled share URL under skyblip.eu/presentations. " \
              "Write each 1920x1080 slide as a <section class=\"slide\">...</section> in body using pure HTML, inline SVG and CSS. " \
              "Do not include JavaScript or put slide numbers on slides because the viewer strips scripts and shows slide numbers in its overlay. " \
              "Call get_presentation_style first to see the shared skyBlip CSS variables and layout classes."
  input_schema properties: {
    title: { type: "string", description: "The presentation's title" },
    body: { type: "string", description: "Pure HTML slides, one <section class=\"slide\">...</section> per slide" },
    css: { type: "string", description: "Optional per-presentation CSS loaded after the shared presentation CSS" }
  }, required: [ "title" ]
  annotations(read_only_hint: false, destructive_hint: false, idempotent_hint: false, open_world_hint: false)

  def self.call(server_context:, title:, body: "", css: "")
    if (actor = admin(server_context))
      presentation = Presentation.new(title:, body:, css:, actor:)
      if presentation.save
        json presentation.to_h
      else
        refused presentation.errors.full_messages.to_sentence
      end
    else
      admins_only
    end
  end
end
