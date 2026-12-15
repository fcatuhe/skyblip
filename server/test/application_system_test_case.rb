require "test_helper"
require "capybara/cuprite"

require_relative "test_helpers/briefing_test_helper"
require_relative "test_helpers/admin_system_test_helper"

module WarmHttpCacheCupriteReset
  CLEAR_STORAGE_TYPES = "cookies,local_storage,indexeddb,service_workers,cache_storage"

  private
    def reset_browser
      context = browser.default_context
      if context.implicit?
        old_targets = context.targets.values.select(&:page?)
        base = @options[:base_url] || capybara_base_url
        if base && (page_target = old_targets.first)
          page_target.page.command("Storage.clearDataForOrigin", origin: base, storageTypes: CLEAR_STORAGE_TYPES)
        end
        browser.command("Browser.resetPermissions")
        fresh = context.create_target
        context.instance_variable_set(:@default_target, fresh)
        old_targets.each do |target|
          browser.command("Target.closeTarget", targetId: target.id) unless target.id == fresh.id
        end
      end
      super
    end
end

Capybara::Cuprite::Driver.prepend(WarmHttpCacheCupriteReset)

class ApplicationSystemTestCase < ActionDispatch::SystemTestCase
  SCREEN_SIZE = [ 1400, 1400 ].freeze

  include BriefingTestHelper

  driven_by :cuprite,
    screen_size: SCREEN_SIZE,
    options: {
      incognito: false,
      process_timeout: 30,
      url_blacklist: [ %r{\Ahttps?://(?!127\.0\.0\.1|localhost)} ]
    }

  JOURNAL_FLUSHED = <<~JS.freeze
    const done = arguments[arguments.length - 1]
    if (!document.querySelector("[data-controller~=journal]")) done(true)
    else import("#skyblip/journal").then(({ sharedJournal }) => sharedJournal().flush()).then(done, error => done(error.message))
  JS

  TEST_TIMINGS = {
    returnEveryMs: 40,
    snapshotSettledMs: 50,
    flushAfterMs: 40,
    bootDelayMs: 0,
    identifyWithinMs: 100,
    readEveryMs: 40,
    recheckMs: 100
  }.freeze

  PAGE_PRELUDE = <<~JS.freeze
    window.__skyblipTestTimings = #{TEST_TIMINGS.to_json}
    window.policyViolations = []
    document.addEventListener("securitypolicyviolation", ({ effectiveDirective, blockedURI }) =>
      policyViolations.push(`${effectiveDirective} ${blockedURI}`))
  JS

  setup { page.driver.browser.page.evaluate_on_new_document(PAGE_PRELUDE) }

  def before_teardown
    super
    if page.current_url.start_with?("http")
      assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
      assert_empty page.evaluate_script("window.policyViolations"), "The content security policy blocked these"
    end
  end

  STIMULUS_CONNECTED = <<~JS.freeze
    window.Stimulus !== undefined && [ ...document.querySelectorAll("[data-controller]") ].every(element =>
      element.dataset.controller.split(/\s+/).filter(Boolean).every(identifier =>
        Stimulus.getControllerForElementAndIdentifier(element, identifier) !== null))
  JS

  COLD_BROWSER_WAIT = 10

  cattr_accessor :browser_warm, default: false

  def visit(...)
    super
    page.document.synchronize(browser_warm ? Capybara.default_max_wait_time : COLD_BROWSER_WAIT) do
      raise Capybara::ExpectationNotMet, "Stimulus has not connected every controller" unless page.evaluate_script(STIMULUS_CONNECTED)
    end
    self.browser_warm = true
  end
end
