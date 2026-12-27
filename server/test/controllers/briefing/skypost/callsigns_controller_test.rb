require "test_helper"

class Briefing::Skypost::CallsignsControllerTest < ActionDispatch::IntegrationTest
  test "rate limits callsign lookups to 60 a minute with a JSON error and Retry-After" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_identity_directory: path) do
        directory = Skypost::IdentityDirectory.build([ [ (6 << 24) | 0x3DD123, "F-CABC" ] ])
        Skypost::IdentityDirectory.store(directory.binary)

        60.times do
          get briefing_skypost_callsigns_path(ids: "063DD123", format: :json)
          assert_response :success
        end

        get briefing_skypost_callsigns_path(ids: "063DD123", format: :json)

        assert_response :too_many_requests
        assert_equal "60", response.headers["Retry-After"]
        assert_equal({ "error" => "rate_limited" }, response.parsed_body)
      end
    end
  end

  test "rate limits rotating IPv6 addresses within one /56 network together" do
    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_identity_directory: path) do
        directory = Skypost::IdentityDirectory.build([ [ (6 << 24) | 0x3DD123, "F-CABC" ] ])
        Skypost::IdentityDirectory.store(directory.binary)

        60.times do |index|
          get briefing_skypost_callsigns_path(ids: "063DD123", format: :json),
            env: { "REMOTE_ADDR" => "2001:db8:2:#{index.to_s(16)}::1" }
          assert_response :success
        end

        get briefing_skypost_callsigns_path(ids: "063DD123", format: :json),
          env: { "REMOTE_ADDR" => "2001:db8:2:ff::9" }

        assert_response :too_many_requests
        assert_equal "60", response.headers["Retry-After"]
        assert_equal({ "error" => "rate_limited" }, response.parsed_body)

        get briefing_skypost_callsigns_path(ids: "063DD123", format: :json),
          env: { "REMOTE_ADDR" => "2001:db8:2:100::1" }
        assert_response :success
      end
    end
  end

  test "rejects nested hash and array ids params as bad request" do
    [ "/briefing/skypost/callsigns?ids[a]=063DD123", "/briefing/skypost/callsigns?ids[]=063DD123" ].each do |path|
      get path
      assert_response :bad_request
      assert_equal({ "error" => "invalid_ids" }, response.parsed_body)
    end
  end

  test "a publicly cached callsigns answer sets no analytics cookies and records no visit" do
    was = Ahoy.api_only
    Ahoy::Event.delete_all
    Ahoy::Visit.delete_all
    Ahoy.api_only = false

    Dir.mktmpdir do |dir|
      path = File.join(dir, "skypost-identities.bin")
      with_config(skypost_identity_directory: path) do
        directory = Skypost::IdentityDirectory.build([ [ (6 << 24) | 0x3DD123, "F-CABC" ] ])
        Skypost::IdentityDirectory.store(directory.binary)

        get briefing_skypost_callsigns_path(ids: "063DD123", format: :json),
          headers: { "User-Agent" => "Mozilla/5.0 (Macintosh; Intel Mac OS X 14_0) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15" }
      end
    end

    assert_response :success
    assert_includes response.headers["Cache-Control"], "public"
    assert_nil response.headers["Set-Cookie"]
    assert_equal 0, Ahoy::Visit.count
    assert_equal 0, Ahoy::Event.count
  ensure
    Ahoy.api_only = was
  end
end
