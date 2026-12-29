require_relative "boot"

require "rails"
require "active_model/railtie"
require "active_job/railtie"
require "active_record/railtie"
require "action_controller/railtie"
require "action_view/railtie"
require "action_cable/engine"
require "rails/test_unit/railtie"

require_relative "../lib/middleware/canonical_host"
require_relative "../lib/middleware/security_headers"
require_relative "../lib/middleware/static_cache_control"

Bundler.require(*Rails.groups)

module Skyblip
  class Application < Rails::Application
    config.load_defaults 8.1

    config.autoload_lib(ignore: %w[assets middleware tasks])

    config.generators.system_tests = nil

    config.assets.paths << Rails.root.join("content_images")
    config.x.public_url = "https://skyblip.eu"
    config.x.indexnow_key = "49e9f1a6656577d68ca66392bedfa32b"
    config.x.repository_url = "https://github.com/fcatuhe/skyblip"
    config.x.contact_email = "contact@skyblip.eu"
    config.x.theme_color = "#F4F1EA"
    config.x.seeed.promo_code = "5GO3A5DD"
    config.x.geolite_city_database = Rails.root.join("storage/GeoLite2-City.mmdb")
    config.x.skypost_not_tracked_list = Rails.root.join("storage/skypost-not-tracked.bin")
    config.x.skypost_identity_directory = Rails.root.join("storage/skypost-identities.bin")
    config.x.simulator_build = nil
    config.x.local_simulator_only = false

    config.x.oaci_chart.tiles = "https://data.geopf.fr/private/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0" \
      "&LAYER=GEOGRAPHICALGRIDSYSTEMS.MAPS.SCAN-OACI&STYLE=normal&TILEMATRIXSET=PM" \
      "&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}&FORMAT=image/jpeg&apikey=ign_scan_ws"
    config.x.oaci_chart.attribution = "© IGN / SIA, carte OACI-VFR"
    config.x.oaci_chart.centre = { latitude: 44.8283, longitude: -0.7156 }
    config.x.oaci_chart.radius_km = 100

    config.x.tracker_lifetime = 13.months
    config.x.retention = 25.months
    config.x.revision = ENV["KAMAL_VERSION"]

    config.i18n.available_locales = %i[ en fr de it es sv nl pl ]
    config.i18n.default_locale = :en

    config.action_dispatch.rescue_responses["Decant::FileNotFound"] = :not_found

    config.middleware.unshift CanonicalHost, config.x.public_url
    config.middleware.insert_before ActionDispatch::Static, SecurityHeaders
    config.middleware.insert_before ActionDispatch::Static, StaticCacheControl

    config.mission_control.jobs.base_controller_class = "Admin::ApplicationController"
    config.mission_control.jobs.http_basic_auth_enabled = false
  end
end
