module CapturesHelper
  def capture_scores(capture)
    capture.scores&.map { |variant, score| "#{variant} #{score}" }&.join(", ")
  end
end
