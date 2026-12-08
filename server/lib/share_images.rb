class ShareImages
  WIDTH = 1200
  HEIGHT = 630
  CARDS = {
    "go" => { name: "Go", protocols: "ADS-L · FLARM", photos: %w[pages/index/skyblip-go-techo.avif] },
    "radar" => { name: "Go", protocols: "ADS-L · FLARM", screen: "pages/skyblip-go/radar.png" },
    "bravo" => { name: "Bravo", protocols: "ADS-B 1090 MHz", photos: %w[pages/skyblip-bravo/seeed-x1.avif] },
    "tango" => { name: "Tango", protocols: "ADS-B · ADS-L · FLARM", photos: %w[pages/index/skyblip-go-techo.avif pages/skyblip-bravo/seeed-x1.avif] },
    "et-voila" => { clicks: %i[cart plug], punchline: "Et voilà\u00a0!", photos: %w[pages/index/skyblip-go-techo.avif] }
  }
  PHOTO_CLASSES = { "pages/skyblip-bravo/seeed-x1.avif" => "photo-x1" }
  DIRECTORY = Rails.root.join("content_images/share")
  TEMPLATE = Rails.root.join("lib/share_images/card.html.erb")
  STYLESHEET = Rails.root.join("lib/share_images/card.css")

  def self.filename(name) = "#{name}.jpg"

  def generate
    require "ferrum"
    FileUtils.mkdir_p(DIRECTORY)

    LocalServer.serving(rack_app) do |base_url|
      browser = Ferrum::Browser.new
      browser.set_viewport(width: WIDTH, height: HEIGHT, scale_factor: 1)
      CARDS.keys.map do |name|
        browser.go_to("#{base_url}/card?#{{ name: }.to_query}")
        browser.network.wait_idle!
        path = DIRECTORY.join(self.class.filename(name))
        browser.screenshot(path: path.to_s, format: "jpeg", quality: 88)
        path
      end
    ensure
      browser&.quit
    end
  end

  private
    def rack_app
      card = ->(env) { [ 200, { "content-type" => "text/html; charset=utf-8" }, [ render_card(Rack::Request.new(env).params) ] ] }
      stylesheet = ->(_env) { [ 200, { "content-type" => "text/css" }, [ STYLESHEET.read ] ] }

      Rack::Builder.app do
        map("/card") { run card }
        map("/card.css") { run stylesheet }
        run Rails.application
      end
    end

    def render_card(params)
      ApplicationController.renderer.render(inline: TEMPLATE.read, locals: { card: CARDS.fetch(params.fetch("name")) })
    end
end
