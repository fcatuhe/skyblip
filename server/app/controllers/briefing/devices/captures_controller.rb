class Briefing::Devices::CapturesController < Briefing::ApplicationController
  skip_after_action :track_action
  rate_limit to: 10, within: 1.hour, with: -> { head :too_many_requests }

  def create
    capture = Capture.new(profile:, scores:, body:, device: params[:device_slug],
      browser: request.headers[Tracing::BROWSER_HEADER].presence)

    if capture.save
      render json: { kept_until: capture.kept_until.iso8601 }, status: :created
    else
      head :unprocessable_content
    end
  end

  private
    def profile = capture_params[:profile]

    def scores = capture_params[:scores]&.to_h

    def capture_params = params.expect(capture: [ :profile, scores: Capture::SCREEN_VARIANTS ])

    def body
      upload = params.expect(capture: [ :body ])[:body]
      upload.read(Capture::MAX_BYTES + 1) if upload.is_a?(ActionDispatch::Http::UploadedFile)
    end
end
