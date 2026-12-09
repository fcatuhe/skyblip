require "bcrypt"

Rails.application.configure do
  BCrypt::Engine.cost = BCrypt::Engine::MIN_COST

  config.enable_reloading = false

  config.eager_load = ENV["CI"].present?

  config.public_file_server.headers = { "cache-control" => "public, max-age=3600" }

  config.consider_all_requests_local = true
  config.cache_store = :null_store
  config.action_controller.cache_store = :memory_store

  config.action_dispatch.show_exceptions = :rescuable

  config.action_controller.allow_forgery_protection = false

  config.active_support.deprecation = :stderr

  config.action_controller.raise_on_missing_callback_actions = true

  config.x.simulator_build = Rails.root.join("../firmware/build/browser").to_s
  config.x.local_simulator_only = true

  routes.default_url_options = { host: "www.example.com", protocol: "https" }
end
