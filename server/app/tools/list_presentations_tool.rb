class ListPresentationsTool < PresentationTool
  tool_name "list_presentations"
  title "List presentations"
  description "List all presentations in skyBlip admin, newest updated first, with their id, title, enabled languages, uncrawled share URLs and slide counts."
  input_schema properties: {}
  annotations(**READING)

  def self.call(server_context:)
    with_admin(server_context) do
      json Presentation.includes(:translations).order(updated_at: :desc).map(&:to_summary_h)
    end
  end
end
