require "test_helper"
require_relative "../../../test_helpers/analytics_test_helper"

class Analytics::Visit::BackfillVisitorSegmentJobTest < ActiveJob::TestCase
  include AnalyticsTestHelper

  setup { clear_analytics }

  test "recomputes non_user visits to user when visitor has authenticated visits" do
    anon_visit = create_visit("visit-anon", "visitor-1")
    create_pageview(anon_visit, "/home", offset: 1.minute)
    Analytics::Visit.compute_now(anon_visit)

    assert Analytics::Visit.find_by(ahoy_visit_id: anon_visit.id).non_user?

    auth_visit = create_visit("visit-auth", "visitor-1", user_id: 42)
    create_pageview(auth_visit, "/home", offset: 1.minute)
    Analytics::Visit.compute_now(auth_visit)

    perform_enqueued_jobs do
      Analytics::Visit::BackfillVisitorSegmentJob.perform_now("visitor-1")
    end

    assert Analytics::Visit.find_by(ahoy_visit_id: anon_visit.id).user?
    assert Analytics::Visit.find_by(ahoy_visit_id: auth_visit.id).user?
  end

  test "no-op when visitor has no authenticated visits" do
    anon_visit = create_visit("visit-anon", "visitor-1")
    create_pageview(anon_visit, "/home", offset: 1.minute)
    Analytics::Visit.compute_now(anon_visit)

    perform_enqueued_jobs do
      Analytics::Visit::BackfillVisitorSegmentJob.perform_now("visitor-1")
    end

    assert Analytics::Visit.find_by(ahoy_visit_id: anon_visit.id).non_user?
  end
end
