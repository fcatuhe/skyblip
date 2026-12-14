module CapturesHelper
  def capture_scores(capture)
    scores, observations = capture.scores.to_h, capture.observations.to_h
    ways = scores.keys | observations.keys
    run = "#{capture.screen_outcome} at #{capture.screen_reached}" if capture.screen_outcome
    [ run, *ways.map { |way| capture_way(way, scores[way], observations[way].to_h) } ].compact.join("; ").presence
  end

  def capture_refresh_summary(times)
    %w[mode1 mode2].filter_map do |mode|
      took = times.values.filter_map { it[mode] }
      "mode #{mode.delete_prefix("mode")} #{took.minmax.uniq.join(" to ")} ms" if took.any?
    end.join(", ")
  end

  def capture_way(way, score, seen)
    answers = seen.except("note").map { |question, answer| "#{question} #{answer}" }
    note = %("#{seen["note"]}") if seen["note"].present?
    [ [ way, score ].compact.join(" "), *answers, note ].compact.join(", ")
  end
end
