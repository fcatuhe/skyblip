module Analytics
  class Visitor
    class Timeline
      VISITS_PER_PAGE = 10
      MARKER_OFFSET = 0.001.seconds

      attr_reader :page

      def initialize(visitor_token:, source: "browser", page: 1, per_page: VISITS_PER_PAGE)
        @visitor_token = visitor_token
        @source = source
        @page = page.to_i
        @per_page = per_page
      end

      def groups
        @groups ||= build_groups
      end

      def more?
        paginated_visits.size > @per_page
      end

      private
        attr_reader :source

        def build_groups
          entries = source_events.map { Entry.from_event(it) } + session_markers
          sorted_entries = entries.sort_by { it.time || Time.zone.at(0) }.reverse

          sorted_entries
            .group_by { it.time&.to_date }
            .sort_by { |date, _| date }
            .reverse
            .map { |date, day_entries| { date: date, events: day_entries } }
        end

        def source_events
          events = visits.flat_map { it.ahoy_visit.events }
          case source
          when "browser" then events.select(&:browser?)
          when "server" then events.reject(&:browser?)
          else events
          end
        end

        def session_markers
          visits.flat_map do |visit|
            event_times = visit.ahoy_visit.events.filter_map(&:time)
            first_time = event_times.min || visit.started_at
            last_time = event_times.max || visit.started_at

            [
              Entry.session_start(time: first_time - MARKER_OFFSET, display_time: visit.started_at, duration: visit.visit_duration),
              Entry.session_end(time: last_time + MARKER_OFFSET, display_time: last_time, duration: visit.visit_duration)
            ]
          end
        end

        def paginated_visits
          @paginated_visits ||= Analytics::Visit
            .joins(:ahoy_visit)
            .includes(ahoy_visit: :events)
            .where(ahoy_visits: { visitor_token: @visitor_token })
            .order(Arel.sql("ahoy_visits.started_at DESC"))
            .offset((@page - 1) * @per_page)
            .limit(@per_page + 1)
            .to_a
        end

        def visits
          @visits ||= paginated_visits.first(@per_page)
        end
    end
  end
end
