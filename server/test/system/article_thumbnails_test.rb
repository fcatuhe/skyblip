require "application_system_test_case"

class ArticleThumbnailsTest < ApplicationSystemTestCase
  test "every thumbnail on the article index fits inside its frame" do
    visit "/articles"
    assert_selector ".tech-figure--card .tech-photo", minimum: 4
    assert_selector ".tech-figure--card .tablet-frame"

    assert_equal [], page.evaluate_script(<<~JS)
      [...document.querySelectorAll(".tech-figure--card")].filter(frame => {
        const outer = frame.getBoundingClientRect()
        const inner = (frame.querySelector(".tablet-frame") || frame.querySelector("img, svg")).getBoundingClientRect()
        return inner.top < outer.top || inner.left < outer.left || inner.bottom > outer.bottom || inner.right > outer.right
      }).map(frame => frame.closest("article").querySelector("h3").textContent.trim())
    JS
    assert_equal [ "contain" ], page.evaluate_script("[...new Set([...document.querySelectorAll('.tech-photo')].map(photo => getComputedStyle(photo).objectFit))]")
  end
end
