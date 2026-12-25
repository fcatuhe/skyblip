module Analytics
  class Visit
    class Section
      CONTROLLER_PATTERNS = {
        admin: /\A(admin\/|mission_control\/|sessions\z)/,
        briefing: /\Abriefing\//,
        presentations: /\Apresentations\z/
      }.freeze

      EMBEDDED_CONTROLLERS = %w[briefing/simulator_builds].freeze

      PATH_PATTERNS = {
        admin: /\A\/(admin|session)(\/|\z)/,
        briefing: /\A(\/[a-z]{2})?\/briefing(\/|\z)/,
        presentations: /\A\/presentations(\/|\z)/
      }.freeze

      def initialize(events)
        @events = events
      end

      def name
        @name ||= from_server_events || from_browser_events
      end

      private
        def from_server_events
          if server_controllers.any?
            matching(CONTROLLER_PATTERNS) { |pattern| server_controllers.any? { it.match?(pattern) } }
          end
        end

        def from_browser_events
          matching(PATH_PATTERNS) { |pattern| page_paths.any? { it.match?(pattern) } }
        end

        def matching(patterns)
          patterns.find { |_section, pattern| yield pattern }&.first || :public
        end

        def server_controllers
          @server_controllers ||= @events.reject(&:browser?).filter_map { it.properties&.dig("controller").presence } - EMBEDDED_CONTROLLERS
        end

        def page_paths
          @page_paths ||= @events.select(&:browser?).filter_map { it.properties&.dig("page") }
        end
    end
  end
end
