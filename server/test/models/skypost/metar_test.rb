require "test_helper"

class Skypost::MetarTest < ActiveSupport::TestCase
  test "finds Bordeaux-Merignac first for coordinates near Bordeaux" do
    nearest = Skypost::Metar.nearest(latitude: 44.8283, longitude: -0.7156)

    assert_equal "LFBD", nearest.first.first.icao
    assert_operator nearest.first.last, :<, 5.0
  end

  test "parses the latest METAR per ICAO and resolves month boundaries" do
    feed = <<~TXT
      AUTO LFBD 312330Z 07004KT 9999 OVC005 07/07 Q1033=
      AUTO LFBD 010000Z 06006KT 9999 OVC005 07/07 Q1034=
      LFBC 010000Z 08005KT 9999 BKN006 06/06 Q9999=
    TXT

    parsed = Skypost::Metar.parse_feed(feed, now: Time.utc(2027, 1, 1, 0, 20, 0))

    assert_equal [ "LFBD" ], parsed.keys
    assert_equal 1034, parsed["LFBD"][:qnh_hpa]
    assert_equal Time.utc(2027, 1, 1, 0, 0, 0).to_i, parsed["LFBD"][:observed_utc_s]
  end

  test "for_position returns the closest station with a fresh QNH and caches it" do
    cache = ActiveSupport::Cache::MemoryStore.new
    now = Time.utc(2026, 12, 26, 0, 30, 0)

    report = vcr("met_no/bordeaux") do
      Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, now:, cache:)
    end

    assert_equal "LFBD", report.icao
    assert_equal 2, report.distance_km
    assert_equal 1034, report.qnh_hpa
    assert_equal Time.utc(2026, 12, 26, 0, 0, 0), report.observed_at

    cached = Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, now:, cache:)
    assert_equal report, cached
  end

  test "for_position skips a stale nearest airfield and falls back to the next nearest active station" do
    cache = ActiveSupport::Cache::MemoryStore.new
    now = Time.utc(2026, 12, 26, 0, 30, 0)

    report = vcr("met_no/bordeaux_fallback") do
      Skypost::Metar.for_position(latitude: 44.8283, longitude: -0.7156, now:, cache:)
    end

    assert_equal "LFBC", report.icao
    assert_equal 1033, report.qnh_hpa
  end

  test "for_position returns nil far outside Europe without hitting the network" do
    assert_nil Skypost::Metar.for_position(latitude: 0.0, longitude: 0.0)
  end
end
