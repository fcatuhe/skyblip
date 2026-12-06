module CapturesHelper
  def capture_scores(capture)
    scores, observations = capture.scores.to_h, capture.observations.to_h
    ways = scores.keys | observations.keys
    ways.map { |way| capture_way(way, scores[way], observations[way].to_h) }.join("; ").presence
  end

  def capture_way(way, score, seen)
    answers = seen.except("note").map { |question, answer| "#{question} #{answer}" }
    note = %("#{seen["note"]}") if seen["note"].present?
    [ [ way, score ].compact.join(" "), *answers, note ].compact.join(", ")
  end
end
