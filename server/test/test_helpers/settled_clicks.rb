module SettledClicks
  BUSY = "html[aria-busy], html[data-turbo-preview], form[aria-busy]"

  ARM = <<~JS.freeze
    ((target, name) => {
      const types = [ "pointerdown", "mousedown", "pointerup", "mouseup", "click", "auxclick", "contextmenu", "dblclick" ]
      const press = { missed: null }
      const check = event => {
        if (!event.isTrusted) return
        const { clientX: x, clientY: y } = event
        const hit = event.composedPath().includes(target) || target.contains(document.elementFromPoint(x, y))
        if (!hit) press.missed ??= `MouseEventFailed: ${name}, ${_cuprite._getSelector(event.target)}, ${x}, ${y}`
        if (press.missed) {
          event.preventDefault()
          event.stopImmediatePropagation()
        }
        if (!press.missed && event.type === "click") press.disarm()
      }
      press.disarm = () => types.forEach(type => removeEventListener(type, check, true))
      types.forEach(type => addEventListener(type, check, true))
      window.guardedPress?.disarm()
      window.guardedPress = press
    })(this, ...arguments)
  JS

  DISARM = <<~JS.freeze
    (() => {
      const press = window.guardedPress
      delete window.guardedPress
      press?.disarm()
      return press?.missed ?? null
    })()
  JS

  def set(...)
    settle
    super
  end

  def select_option
    settle
    super
  end

  private
    def prepare_and_click(name, keys, options, **click)
      settle
      if options.values_at(:x, :y).any?
        super
      else
        command { node.evaluate(ARM, name.to_s) }
        super
        if (missed = driver.evaluate_script(DISARM))
          raise Capybara::Cuprite::MouseEventFailed, missed
        end
      end
      settle
    end

    def settle
      timer = Capybara::Helpers.timer(expire_in: Capybara.default_max_wait_time)
      while driver.evaluate_script("document.querySelector(#{BUSY.to_json}) !== null")
        raise Capybara::ExpectationNotMet, "The page did not finish loading #{driver.current_url}" if timer.expired?

        sleep 0.01
      end
    end
end

Capybara::Cuprite::Node.prepend(SettledClicks)
