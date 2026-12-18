require "test_helper"

class Releases::AssetsControllerTest < ActionDispatch::IntegrationTest
  test "firmware is fetched through our origin and has immutable caching" do
    VCR.use_cassette("github/releases") do
      VCR.use_cassette("github/firmware") { get "/releases/dev-1765/skyblip-go-dev-1765.signed.bin" }
    end

    assert_response :success
    assert_equal "application/octet-stream", response.media_type
    assert_includes response.headers["Cache-Control"], "immutable"
    assert response.body.bytesize > 1000
  end

  test "a cached release asset is served on the next request without reaching GitHub" do
    with_memory_cache do
      VCR.use_cassette("github/releases") do
        VCR.use_cassette("github/firmware") { get "/releases/dev-1765/skyblip-go-dev-1765.signed.bin" }
      end
      first_body = response.body

      get "/releases/dev-1765/skyblip-go-dev-1765.signed.bin"

      assert_response :success
      assert_equal "application/octet-stream", response.media_type
      assert_equal first_body, response.body
    end
  end

  test "a release's .uf2 is fetched through our origin, for a USB install to write" do
    VCR.use_cassette("github/installers") do
      get "/releases/dev-1860/skyblip-bravo-dev-1860.uf2"
    end

    assert_response :success
    assert_equal "application/octet-stream", response.media_type
    assert_equal 0, response.body.bytesize % 512
  end

  test "stable release tags, whose names hold dots, route to the proxy" do
    route = Rails.application.routes.recognize_path("/releases/v0.1.0/skyblip-simulator.wasm", method: :get)

    assert_equal "releases/assets", route.fetch(:controller)
    assert_equal "v0.1.0", route.fetch(:release_tag)
    assert_equal "skyblip-simulator.wasm", route.fetch(:file)
  end

  test "only release tags and approved file names can be fetched" do
    [ "/releases/main/config.yml", "/releases/dev-1005/console.html", "/releases/dev-1005/evil.js" ].each do |path|
      get path
      assert_response :not_found
    end
  end

  test "a stranger gets 30 assets a minute, then a 429 that says when to come back" do
    30.times do
      get "/releases/main/config.yml"
      assert_response :not_found
    end

    get "/releases/main/config.yml"

    assert_response :too_many_requests
    assert_equal "60", response.headers["Retry-After"]
  end

  test "the local simulator build is served uncached, outside the limit, and only its runtime files" do
    31.times do
      get "/releases/local/skyblip-simulator-scenarios.json"
      assert_response :not_found
    end

    with_config(simulator_build: nil) do
      get "/releases/local/skyblip-simulator.js"
      assert_response :not_found
    end

    Dir.mktmpdir do |directory|
      Release::SIMULATOR_RUNTIME.each { |file| File.write(File.join(directory, file), "export {}") }

      with_config(simulator_build: directory) { get "/releases/local/skyblip-simulator.js" }
    end

    assert_response :success
    assert_equal "text/javascript", response.media_type
    assert_includes response.headers["Cache-Control"], "no-cache"
  end

  test "a GitHub that cannot list the releases answers 502, not a 500" do
    VCR.use_cassette("github/unavailable") { get "/releases/dev-1765/skyblip-go-dev-1765.signed.bin" }

    assert_response :bad_gateway
  end

  test "a tag or a file no published release holds is refused without a download" do
    VCR.use_cassette("github/releases", allow_playback_repeats: true) do
      [ "/releases/dev-9999/skyblip-go-dev-9999.signed.bin", "/releases/dev-1765/skyblip-go-dev-1764.signed.bin" ].each do |path|
        get path
        assert_response :not_found
      end
    end
  end
end
