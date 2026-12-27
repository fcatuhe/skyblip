require "test_helper"
require "capybara/cuprite"
require "puma/log_writer"

require_relative "test_helpers/system_test_server"
require_relative "test_helpers/settled_clicks"
require_relative "test_helpers/briefing_test_helper"
require_relative "test_helpers/admin_system_test_helper"

module PumaErrorBacktrace
  BACKTRACE_LINES = 30

  def unknown_error(error, req = nil, text = "Unknown error")
    super
    if (lines = error.backtrace&.first(BACKTRACE_LINES))
      @error_logger.ioerr.write("#{lines.join("\n")}\n")
      @error_logger.ioerr.flush
    end
  rescue IOError, SystemCallError
    nil
  end
end

Puma::LogWriter.prepend(PumaErrorBacktrace)

Signal.trap("USR1") do
  output = +""
  output << "=== SIGUSR1 PID=#{Process.pid} ===\n"
  Thread.list.each do |thread|
    output << "--- #{thread.inspect} (#{thread.status}) ---\n"
    output << "#{(thread.backtrace || []).first(30).join("\n")}\n"
  end
  $stderr.write(output)
  $stderr.flush
rescue IOError, SystemCallError
  nil
end

module WarmHttpCacheCupriteReset
  CLEAR_STORAGE_TYPES = "cookies,local_storage,indexeddb,service_workers,cache_storage"
  CLOSE_TIMEOUT_SECONDS = 5.0
  CLOSE_POLL_SECONDS = 0.005

  private
    def start_browser
      super.tap { |started| replace_implicit_pages(started) }
    end

    def reset_browser
      context = browser.default_context
      if context.implicit?
        browser.command("Browser.resetPermissions")
        replace_implicit_pages(browser)
        clear_storage_no_open_page_can_write_back(context)
      end
      super
    end

    def clear_storage_no_open_page_can_write_back(context)
      if (base = @options[:base_url] || capybara_base_url)
        context.default_target.command("Storage.clearDataForOrigin", origin: base, storageTypes: CLEAR_STORAGE_TYPES)
      end
    end

    def replace_implicit_pages(target_browser)
      context = target_browser.default_context
      return unless context.implicit?

      old_targets = context.targets.values.select(&:page?)
      fresh = context.create_target
      context.instance_variable_set(:@default_target, fresh)
      closing_ids = []
      old_targets.each do |target|
        next if target.id == fresh.id

        closing_ids << target.id
        target_browser.command("Target.closeTarget", targetId: target.id)
        context.delete_target(target.id)
      rescue Ferrum::NoSuchTargetError, Ferrum::BrowserError
        context.delete_target(target.id)
      end
      wait_for_targets_closed(target_browser, closing_ids)
    end

    def wait_for_targets_closed(target_browser, closing_ids)
      return if closing_ids.empty?

      deadline = Process.clock_gettime(Process::CLOCK_MONOTONIC) + CLOSE_TIMEOUT_SECONDS
      loop do
        live_ids = target_browser.command("Target.getTargets")["targetInfos"].map { it["targetId"] }
        break if (closing_ids & live_ids).empty?
        break if Process.clock_gettime(Process::CLOCK_MONOTONIC) >= deadline

        sleep CLOSE_POLL_SECONDS
      end
    end
end

Capybara::Cuprite::Driver.prepend(WarmHttpCacheCupriteReset)
Capybara.default_max_wait_time = 10
Capybara.server_host = SystemTestServer::HOST
Capybara.register_server(:held_port) { |app| ApplicationSystemTestCase.server.run(app) }
Capybara.server = :held_port

ActiveSupport::Testing::Parallelization.run_cleanup_hooks.unshift(proc { ApplicationSystemTestCase.stop_server })

class ApplicationSystemTestCase < ActionDispatch::SystemTestCase
  SCREEN_SIZE = [ 1400, 1400 ].freeze

  include BriefingTestHelper

  driven_by :cuprite,
    screen_size: SCREEN_SIZE,
    options: {
      incognito: false,
      process_timeout: 30,
      timeout: 15,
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
    recheckMs: 100,
    androidReconnectCooldownMs: 0,
    usbOpenRetryMs: 100,
    usbOpenIntervalMs: 10,
    retryDelayMs: 10,
    espDelayMs: 0,
    espProbeWithinMs: 20,
    espSyncTimeoutMs: 20
  }.freeze

  PAGE_PRELUDE = <<~JS.freeze
    window.__skyblipTestTimings = #{TEST_TIMINGS.to_json}
    window.policyViolations = []
    document.addEventListener("securitypolicyviolation", ({ effectiveDirective, blockedURI }) =>
      policyViolations.push(`${effectiveDirective} ${blockedURI}`))
  JS

  cattr_accessor :server

  def self.hold_port
    self.server ||= SystemTestServer.new.tap { Capybara.server_port = it.port }
  end

  def self.stop_server
    if server
      Capybara.current_session.quit
      server.stop
    end
  end

  setup { self.class.hold_port }
  setup { page.driver.browser.page.evaluate_on_new_document(PAGE_PRELUDE) }

  def before_teardown
    super
    if page.current_url.start_with?("http")
      assert_equal true, page.evaluate_async_script(JOURNAL_FLUSHED)
      assert_empty page.evaluate_script("window.policyViolations"), "The content security policy blocked these"
    end
  end

  def teardown
    teardown_without_webmock
  end

  def after_teardown
    super
  ensure
    VCR.eject_cassette while VCR.current_cassette
    WebMock.reset!
  end

  STIMULUS_CONNECTED = <<~JS.freeze
    window.Stimulus !== undefined && [ ...document.querySelectorAll("[data-controller]") ].every(element =>
      element.dataset.controller.split(/\s+/).filter(Boolean).every(identifier =>
        Stimulus.getControllerForElementAndIdentifier(element, identifier) !== null))
  JS

  def visit(...)
    super
    page.document.synchronize do
      raise Capybara::ExpectationNotMet, "Stimulus has not connected every controller" unless page.evaluate_script(STIMULUS_CONNECTED)
    end
  end
end
