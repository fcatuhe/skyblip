require "test_helper"

class Content::IndexNowIntegrationTest < ActionDispatch::IntegrationTest
  test "serves the IndexNow verification key file at the site root" do
    key = Rails.application.config.x.indexnow_key
    get "/#{key}.txt"

    assert_response :success
    assert_equal key, response.body
  end
end
