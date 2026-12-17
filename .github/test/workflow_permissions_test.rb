require "minitest/autorun"
require "yaml"

class WorkflowPermissionsTest < Minitest::Test
  ROOT = File.expand_path("../..", __dir__)
  PINNED = /\A[\w.-]+\/[\w.\/-]+@\h{40}\z/

  def test_every_workflow_keeps_its_default_permissions_read_only
    workflow_files.each do |path|
      name = File.basename(path)
      permissions = YAML.load_file(path).fetch("permissions")

      assert_kind_of Hash, permissions, "#{name} must declare top-level permissions"
      refute permissions.value?("write"), "#{name} grants top-level write permissions: #{permissions.inspect}"
    end
  end

  def test_every_action_in_a_job_with_secrets_or_write_permissions_is_pinned_by_commit
    workflow_files.each do |path|
      name = File.basename(path)
      workflow = YAML.load_file(path)
      top_write = workflow.fetch("permissions", {}).value?("write")

      workflow.fetch("jobs").each do |job_name, job|
        next unless top_write || privileged?(job)

        job.fetch("steps", []).filter_map { it["uses"] }.each do |action|
          assert_match PINNED, action, "#{name} #{job_name}"
        end
      end
    end
  end

  def test_nightly_grants_issues_write_only_to_fuzzing_jobs_and_drops_git_credentials
    nightly = YAML.load_file(File.join(ROOT, ".github/workflows/nightly.yml"))
    assert_equal({ "contents" => "read" }, nightly.fetch("permissions"))

    jobs = nightly.fetch("jobs")
    issue_writers = jobs.select { |_name, job| job.dig("permissions", "issues") == "write" }.keys.sort
    assert_equal %w[fuzz-rig-nightly fuzz-wire-nightly], issue_writers

    (jobs.keys - issue_writers).each do |job_name|
      refute jobs.fetch(job_name).fetch("permissions", {}).value?("write"), "#{job_name} should not hold write permissions"
    end

    issue_writers.each do |job_name|
      checkouts = jobs.fetch(job_name).fetch("steps").select { |step| step["uses"].to_s.start_with?("actions/checkout@") }
      refute_empty checkouts, job_name
      checkouts.each do |step|
        assert_equal false, step.dig("with", "persist-credentials"), "#{job_name} checkout must set persist-credentials: false"
      end
    end
  end

  private
    def workflow_files
      Dir.glob(File.join(ROOT, ".github/workflows/*.yml")).sort
    end

    def privileged?(job)
      job.key?("environment") || job.to_s.include?("secrets.") || job.fetch("permissions", {}).value?("write")
    end
end
