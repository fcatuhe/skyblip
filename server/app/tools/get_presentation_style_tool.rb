class GetPresentationStyleTool < ApplicationTool
  tool_name "get_presentation_style"
  title "Get shared presentation CSS"
  description "Read the shared CSS loaded on all skyBlip presentations after the 1920x1080 stage shell and before per-presentation CSS. " \
              "Read this before authoring slides to see the available skyBlip variables, typography and layout classes."
  input_schema properties: {}
  annotations(**READING)

  def self.call(server_context:)
    if admin(server_context)
      json Presentation::Style.current.to_h
    else
      admins_only
    end
  end
end
