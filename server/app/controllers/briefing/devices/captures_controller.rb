class Briefing::Devices::CapturesController < Briefing::ApplicationController
  skip_after_action :track_action
  rate_limit to: 10, within: 1.hour, name: :hourly, by: -> { Unit.network_of(request.remote_ip) || request.remote_ip },
    with: -> { head :too_many_requests, retry_after: 1.hour.to_i }
  rate_limit to: 15, within: 1.day, name: :daily, by: -> { Unit.network_of(request.remote_ip) || request.remote_ip },
    with: -> { head :too_many_requests, retry_after: 1.day.to_i }

  def create
    capture = Capture.new(profile:, scores:, observations:, body:, device: params[:device_slug],
      browser: request.headers[Tracing::BROWSER_HEADER].presence)

    case result = capture.store(scores:, observations:)
    when :created
      render json: receipt(capture), status: :created
    when Capture
      render json: receipt(result)
    when :daily_cap
      Rails.logger.error "Captures: daily cap reached, refusing new upload for #{capture.device}"
      head :too_many_requests, retry_after: seconds_until_tomorrow
    else
      head :unprocessable_content
    end
  end

  private
    def receipt(capture) = { kept_until: capture.kept_until.iso8601 }

    def seconds_until_tomorrow = [ (Time.current.tomorrow.beginning_of_day - Time.current).ceil, 1 ].max

    def profile = capture_params[:profile]

    def scores = capture_params[:scores]&.to_h

    def observations = capture_params[:observations]&.to_h

    def capture_params
      params.expect(capture: [ :profile, scores: Capture::SCREEN_VARIANTS,
        observations: Capture::SCREEN_VARIANTS.index_with { Capture::SCREEN_QUESTIONS } ])
    end

    def body
      upload = params.expect(capture: [ :body ])[:body]
      upload.read(Capture::MAX_BYTES + 1) if upload.is_a?(ActionDispatch::Http::UploadedFile)
    end
end
