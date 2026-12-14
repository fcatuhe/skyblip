require "test_helper"

class BriefingHelperTest < ActionView::TestCase
  test "a release is named by its tag, and a development build by its version with the build" do
    assert_equal "v0.8.0", version_name(release("v0.8.0", name: "skyBlip 0.8.0"))
    assert_equal "0.8.0+2405", version_name(release("dev-2405", name: "skyBlip dev 0.8.0+2405", prerelease: true))
  end

  test "only a Bravo offers the Mode S capture, since only it hears 1090 MHz" do
    assert_includes capture_profile_names("bravo-3f2a").keys, :mode_s
    assert_not_includes capture_profile_names("go-00012a").keys, :mode_s
    assert_includes capture_profile_names("go-00012a").keys, :full
  end

  test "only a Bravo's capture hint explains the Mode S capture" do
    assert_includes capture_hint("bravo-3f2a"), "1090 MHz"
    assert_not_includes capture_hint("go-00012a"), "Mode S"
  end

  test "the capture profiles leave out the screen test, which has its own page" do
    assert_not_includes capture_profile_names("go-00012a").keys, :screen
    assert_not_includes capture_profile_names("bravo-3f2a").keys, :screen
    assert_not_includes capture_hint("go-00012a"), "Screen test"
  end

  test "each way of the screen test asks its questions in the order the pilot sees them, the reference square last" do
    questions = screen_test_questions("vcom")

    assert_equal %w[first trend score numbers white reference], questions.map(&:first)
    assert_equal [ "observations[vcom][reference]", %w[same lighter darker] ], questions.assoc("reference").drop(1)
    assert_equal [ "observations[vcom][first]", %w[black grey gradient faint] ], questions.assoc("first").drop(1)
    assert_equal [ "scores[vcom]", %w[black grey gone] ], questions.assoc("score").drop(1)
    assert_equal [ "observations[vcom][white]", %w[clean grey patterned] ], questions.assoc("white").drop(1)
  end

  private
    def release(tag, name:, prerelease: false)
      Release.new("tag_name" => tag, "name" => name, "prerelease" => prerelease, "created_at" => "2026-11-24T00:00:00Z", "assets" => [], "body" => nil)
    end
end
