class IndexEventsForReviewQueries < ActiveRecord::Migration[8.1]
  def change
    add_index :events,
      "name, occurred_at, json_extract(payload, '$.controller'), json_extract(payload, '$.action'), json_extract(payload, '$.duration_ms'), json_extract(payload, '$.status')",
      name: "index_events_on_request_completed_metrics",
      where: "name = 'action_controller.request_completed'"

    add_index :events,
      "name, occurred_at, json_extract(payload, '$.job_class')",
      name: "index_events_on_failed_jobs",
      where: "name = 'active_job.completed' AND json_extract(payload, '$.exception_class') IS NOT NULL"
  end
end
