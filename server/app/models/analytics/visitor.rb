module Analytics
  class Visitor
    SOURCES = %w[all server browser].freeze
    METADATA_DISPLAY_KEYS = %i[referrer country region city browser os device].freeze

    Activation = Data.define(:time, :unit_id, :device, :browser)

    attr_reader :visitor_token, :source

    def initialize(visitor_token:, source: "browser", page: 1)
      @visitor_token = visitor_token
      @source = SOURCES.include?(source) ? source : "browser"
      @page = page.to_i
    end

    def metrics
      @metrics ||= begin
        row = analytics_visits.select(
          "COUNT(*) AS visits_count",
          "SUM(analytics_visits.pageviews_count) AS views",
          "SUM(analytics_visits.visit_duration) AS visit_duration"
        ).take

        {
          visits: row.visits_count,
          views: row.views,
          events: Ahoy::Event.where(visit_id: analytics_visits.select(:ahoy_visit_id)).server_side.count,
          visit_duration: row.visit_duration || 0
        }
      end
    end

    def metadata
      @metadata ||= {
        all_user_ids: analytics_visits.where.not(user_id: nil).distinct.pluck(:user_id),
        first_seen: first_visit&.started_at,
        last_seen: [ last_visit&.started_at, last_event_time ].compact.max,
        referrer: first_visit&.referring_domain.presence || "Direct",
        country: last_visit&.country,
        country_code: last_visit&.country_code,
        region: last_visit&.region,
        city: last_visit&.city,
        browser: last_visit&.browser,
        os: last_visit&.os,
        device: last_visit&.device_type
      }
    end

    def users
      @users ||= User.where(id: metadata[:all_user_ids]).index_by(&:id)
    end

    def activations
      @activations ||= Ahoy::Event.where(name: Ahoy::Event::UNIT_ACTIVATED, visit_id: analytics_visits.select(:ahoy_visit_id)).order(:time)
        .map { Activation.new(time: it.time, unit_id: it.props[:unit_id], device: it.props[:device], browser: it.props[:browser]) }
    end

    def timeline
      @timeline ||= Timeline.new(visitor_token: visitor_token, source: source, page: @page)
    end

    private
      def analytics_visits
        Analytics::Visit
          .joins(:ahoy_visit)
          .where(ahoy_visits: { visitor_token: visitor_token })
          .order(Arel.sql("ahoy_visits.started_at"))
      end

      def first_visit
        @first_visit ||= analytics_visits.includes(:ahoy_visit).first
      end

      def last_visit
        @last_visit ||= analytics_visits.includes(:ahoy_visit).last
      end

      def last_event_time
        @last_event_time ||= Analytics.parse_time(
          Ahoy::Event.where(visit_id: analytics_visits.select(:ahoy_visit_id)).maximum(:time)
        )
      end
  end
end
