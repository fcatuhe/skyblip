module AdminSystemTestHelper
  def sign_in_on_the_page(email: "francois@skyblip.test", password: "secret-password")
    visit new_session_path
    fill_in "Email", with: email
    fill_in "Password", with: password
    click_button "Sign in"
    assert_selector ".site-nav-manage", text: "Admin", wait: 10
  end
end
