class StaticCacheControl
  PATHS = %w[/robots.txt /sitemap.xml /sitemap.xml.gz].freeze

  def initialize(app, max_age: 1.hour)
    @app = app
    @cache_control = "public, max-age=#{max_age.to_i}"
  end

  def call(env)
    status, headers, body = @app.call(env)

    if status == 200 && PATHS.include?(env["PATH_INFO"])
      headers["cache-control"] = @cache_control
    end

    [ status, headers, body ]
  end
end
