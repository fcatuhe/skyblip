require "active_support/core_ext/integer/time"

Rails.application.configure do
  config.enable_reloading = true

  config.eager_load = false

  config.consider_all_requests_local = true

  config.server_timing = true

  if Rails.root.join("tmp/caching-dev.txt").exist?
    config.action_controller.perform_caching = true
    config.action_controller.enable_fragment_cache_logging = true
    config.public_file_server.headers = { "cache-control" => "public, max-age=#{2.days.to_i}" }
  else
    config.action_controller.perform_caching = false
  end

  config.cache_store = :memory_store

  config.active_support.deprecation = :log

  config.action_dispatch.verbose_redirect_logs = true

  config.assets.quiet = true

  config.action_view.annotate_rendered_view_with_filenames = true

  config.action_controller.raise_on_missing_callback_actions = true

  config.hotwire.spark.html_paths += %w[ content ]
  config.watchable_dirs["content"] = %w[ erb ]

  config.hosts = [
    "skyblip.localhost",
    "localhost",
    "127.0.0.1",
    /.*\.ts\.net/
  ]

  routes.default_url_options = { host: config.hosts.first, port: ENV.fetch("PORT", 8119) }

  config.x.simulator_build = Rails.root.join("../firmware/build/browser").to_s
end
