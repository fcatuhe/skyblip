Rails.application.config.to_prepare do
  MissionControl::Jobs::ApplicationController.skip_around_action :set_current_locale
end
