require "test_helper"
require_relative "../../../test_helpers/analytics_test_helper"

class Analytics::Visit::ComputeJobTest < ActiveJob::TestCase
  include AnalyticsTestHelper

  setup { clear_analytics }

  test "perform creates analytics visit record" do
    visit = create_visit("visit-1", "visitor-1", landing_page: "/home")

    create_pageview(visit, "/home", offset: 1.minute)

    Analytics::Visit::ComputeJob.perform_now(visit)

    analytics = Analytics::Visit.find_by(ahoy_visit_id: visit.id)
    assert_not_nil analytics
    assert_equal 1, analytics.pageviews_count
    assert_equal "/home", analytics.entry_path
  end

  test "compute_later enqueues job" do
    visit = create_visit("visit-1", "visitor-1")

    assert_enqueued_with(job: Analytics::Visit::ComputeJob, args: [ visit ]) do
      Analytics::Visit.compute_later(visit)
    end
  end
end
