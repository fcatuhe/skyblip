class ListPresentationsTool < ApplicationTool
  tool_name "list_presentations"
  title "List presentations"
  description "List all presentations in skyBlip admin, newest updated first, with their id, title, enabled languages, uncrawled share URLs and slide counts."
  input_schema properties: {}
  annotations(**READING)

  def self.call(server_context:)
    if admin(server_context)
      json Presentation.includes(:translations).order(updated_at: :desc).map(&:to_summary_h)
    else
      admins_only
    end
  end
end
