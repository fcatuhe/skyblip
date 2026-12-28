Rails.application.routes.draw do
  constraints ->(request) { request.original_fullpath.match?(%r{\A/[^?]+/(\?|\z)}) } do
    get "*path", format: false, to: redirect { |_params, request| request.fullpath }
  end

  get "up" => "rails/health#show", as: :rails_health_check

  resource :mcp, only: %i[show create destroy] do
    resource :server_card, only: :show, path: "server-card", module: :mcps
    match "server-card", to: "mcps/server_cards#show", via: :options
  end

  namespace :oauth do
    resource :authorization, only: %i[new create destroy]
    resource :token, only: :create
    resource :revocation, only: :create
  end

  scope ".well-known", module: :oauth do
    resource :authorization_server, only: :show, path: "oauth-authorization-server"
    resource :protected_resource, only: :show, path: "oauth-protected-resource/admin/mcp"
  end

  scope ".well-known", format: false do
    resource :ard, only: :show, path: "ard.json", controller: :ai_catalogs
    resource :ai_catalog, only: :show, path: "ai-catalog.json"
  end

  get "/.well-known/*", to: ->(_env) { [ 204, {}, [] ] }

  mount Ahoy::Engine, at: :hoy

  resource :session, only: %i[new create destroy]
  resources :events, only: :create

  namespace :admin do
    resource :mcp, only: %i[show create destroy]
    resource :analytics, only: :show do
      scope module: :analytics do
        resources :visitors, only: %i[index show], param: :visitor_token
      end
    end
    resource :insights, only: :show
    resources :events, only: :index
    resources :errors, only: %i[index show], param: :fingerprint do
      resource :resolution, only: %i[create destroy], module: :errors
    end
    resources :agents, only: %i[index destroy]
    resources :users
    resources :units, only: %i[index show]
    resource :activation_cap, only: %i[edit update]
    resources :captures, only: %i[index show]
    scope :presentations, as: :presentation, module: :presentations do
      resource :style, only: %i[edit update]
    end
    resources :presentations do
      resources :translations, only: %i[new create edit update destroy], module: :presentations, param: :locale
    end
    resources :unit_keys, only: [] do
      scope module: :unit_keys do
        resource :promotion, only: :create
        resource :revocation, only: :create
      end
    end
    mount MissionControl::Jobs::Engine, at: :jobs
  end

  namespace :activation do
    resources :challenges, only: :create
    resources :registrations, only: :create
  end

  namespace :attestation do
    resources :challenges, only: :create
    resources :statements, only: :create
  end

  resources :releases, only: [], param: :tag do
    resources :assets, only: :show, module: :releases, path: "", param: :file,
      format: false, constraints: { release_tag: /[^\/]+/, file: /[^\/]+/ }
  end

  get "activate", to: redirect("/briefing/activate")
  get "setup", to: redirect("/briefing/setup")
  get "fr/activer", to: redirect("/briefing/activate")
  %w[update configure manage].each { |path| get path, to: redirect("/briefing") }
  %w[mettre-a-jour regler mise-a-jour].each { |path| get "fr/#{path}", to: redirect("/briefing") }
  get "fr/briefing(/*path)", format: false, to: redirect { |_params, request| request.fullpath.delete_prefix("/fr") }
  get "features", to: redirect("/go")
  get "fr/fonctionnalites", to: redirect("/fr/go")
  get "fr/s-equiper", to: redirect("/fr/acheter")
  get "simple-comme-bonjour", to: redirect("/fr/et-voila")
  get "ads-l-registry", to: redirect("/easa/ads-l/registry")
  get "ads-l-registry/nmea", to: redirect("/easa/ads-l/nmea")
  %w[registry callsign conformity nmea questions].each do |page|
    get "ads-l/#{page}", to: redirect("/easa/ads-l/#{page}")
  end
  get "compare/apps", to: redirect("/navigation-apps")
  get "fr/comparatif/applications", to: redirect("/fr/applications-de-navigation")
  get "de/vergleich/apps", to: redirect("/de/navigations-apps")
  get "es/comparativa/aplicaciones", to: redirect("/es/aplicaciones-de-navegacion")
  get "it/confronto/app", to: redirect("/it/app-di-navigazione")

  namespace :briefing do
    root "devices#index"
    resource :manifest, only: :show, defaults: { format: :json }
    resources :releases, only: :show, param: :product, defaults: { format: :json }, constraints: { product: Regexp.union(Briefing::Product.codes) }
    resources :devices, only: :show, param: :slug, constraints: { slug: /(go|bravo|post)-[0-9a-f]+/ } do
      resource :firmware, only: :show, module: :devices do
        resource :channel, only: :show, module: :firmwares
      end
      resource :diagnostics, only: :show, module: :devices
      resource :screen_test, only: :show, module: :devices, constraints: { device_slug: /go-[0-9a-f]+/ }
      resource :browsers, only: :show, module: :devices
      resource :terminal, only: :show, module: :devices
      resource :handoff, only: :show, module: :devices, defaults: { format: :svg }
      resources :captures, only: :create, module: :devices, constraints: { device_slug: /(go|bravo)-[0-9a-f]+/ }
    end
    resource :activation, only: :show, path: "activate"
    resource :setup, only: :show do
      resource :handoff, only: :show, module: :setups, defaults: { format: :svg }
    end
    resource :installer, only: :show
    resource :preferences, only: :show
    resource :tools, only: :show
    resource :firmwares, only: :show
    resource :simulator_build, only: :show
    resource :prompt_glass, only: :show
    resource :simulator, only: :show
    resource :console, only: :show
    resource :comparison, only: :show
    resource :ownship, only: :show

    namespace :skypost do
      root to: redirect("/briefing")
      get "install", to: redirect { |_params, request| Briefing::SetupHints.station_path(request.query_parameters) }, as: :install
      get "stations/:slug", to: redirect("/briefing/devices/%{slug}"), as: :station, constraints: { slug: /post-[0-9a-f]+/ }
      resource :not_tracked, only: :show
      resource :metar, only: :show, defaults: { format: :json }
      resource :callsigns, only: :show, defaults: { format: :json }
    end
  end

  get "presentations/:slug", to: "presentations#show", as: :presentation
  get "presentations", to: "presentations#show"

  scope "(:locale)", locale: /#{I18n.available_locales.without(I18n.default_locale).join("|")}/ do
    get "blog", format: /md/, to: redirect { |params, request|
      prefix = params[:locale] ? "/#{params[:locale]}" : ""
      suffix = params[:format] ? ".#{params[:format]}" : ""
      query = request.query_string.presence&.then { "?#{it}" }
      "#{prefix}/articles#{suffix}#{query}"
    }
    get "blog/*slug", format: false, to: redirect { |params, request|
      prefix = params[:locale] ? "/#{params[:locale]}" : ""
      query = request.query_string.presence&.then { "?#{it}" }
      "#{prefix}/articles/#{params[:slug]}#{query}"
    }

    scope module: :content, as: :content, format: false do
      resource :llms, only: :show, path: "llms.txt", defaults: { format: :text }
      resource :llms_full, only: :show, path: "llms-full.txt", controller: :llms_full, defaults: { format: :text }
      resource :feed, only: :show, path: "feed.atom", defaults: { format: :atom }
    end

    draw :content
  end
end
