module AdminSystemTestHelper
  SCROLLING_SIDEWAYS = <<~JS.freeze
    [document.documentElement, ...document.querySelectorAll(".table-scroll")]
      .filter(element => element.scrollWidth > element.clientWidth + 1)
      .map(element => element === document.documentElement ? "the page" : element.querySelector("thead")?.textContent.trim().replace(/\\s+/g, " "))
  JS

  def sign_in_on_the_page(email: "francois@skyblip.test", password: "secret-password")
    visit new_session_path
    fill_in "Email", with: email
    fill_in "Password", with: password
    click_button "Sign in"
    assert_selector ".site-nav-manage", text: "Admin", wait: 10
  end

  def assert_no_sideways_scroll(where)
    assert_empty page.evaluate_script(SCROLLING_SIDEWAYS), "Scrolls sideways on #{where}"
  end
end
