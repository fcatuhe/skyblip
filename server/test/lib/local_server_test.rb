require "test_helper"
require "net/http"

class LocalServerTest < ActiveSupport::TestCase
  test "serves requests with a host development authorizes" do
    app = ActionDispatch::HostAuthorization.new(
      ->(_env) { [ 200, { "content-type" => "text/plain" }, [ "ok" ] ] },
      development_allowed_hosts
    )

    LocalServer.serving(app) do |base_url|
      uri = URI(base_url)
      response = Net::HTTP.start("127.0.0.1", uri.port) do |http|
        http.get("/assets/test.css", "Host" => "#{uri.host}:#{uri.port}")
      end

      assert_equal "200", response.code
      assert_equal "ok", response.body
    end
  end

  private
    def development_allowed_hosts
      source = Rails.root.join("config/environments/development.rb").read
      block = source[/config\.hosts\s*=\s*\[([^\]]+)\]/m, 1]
      assert block, "expected config.hosts in config/environments/development.rb"
      block.scan(/"([^"]+)"/).flatten
    end
end
