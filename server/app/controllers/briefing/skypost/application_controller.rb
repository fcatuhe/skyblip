class Briefing::Skypost::ApplicationController < Briefing::ApplicationController
  layout -> { turbo_frame_request? ? "turbo_rails/frame" : "skypost" }
end
