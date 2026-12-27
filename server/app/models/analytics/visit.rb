module Analytics
  class Visit < AnalyticsRecord
    self.table_name = "analytics_visits"

    include Filterable
    include Measurable

    belongs_to :ahoy_visit, class_name: "Ahoy::Visit"

    delegate :visitor_token, :started_at, :referring_domain,
             :browser, :os, :device_type, :country, :country_code,
             :region, :city, to: :ahoy_visit

    enum :segment, %w[non_user user internal].index_by(&:itself)
    enum :channel, %w[direct search social email referral].index_by(&:itself)
    enum :entry_section, %w[public briefing presentations admin].index_by(&:itself), prefix: :section

    scope :filter_by_segment, ->(value) { where(segment: value) }
    scope :filter_by_channel, ->(value) { where(channel: value) }
    scope :filter_by_section, ->(value) { where(entry_section: value) }
    scope :filter_by_entry,   ->(value) { where(entry_path: value == "unknown" ? [ nil, "" ] : value) }
    scope :filter_by_exit,    ->(value) { where(exit_path: value == "unknown" ? [ nil, "" ] : value) }
    scope :filter_by_path,    ->(value) {
      if value == "unknown"
        where("analytics_visits.page_paths IS NULL OR analytics_visits.page_paths = '[]' OR json_array_length(analytics_visits.page_paths) = 0")
      else
        where("EXISTS (SELECT 1 FROM json_each(analytics_visits.page_paths) WHERE json_each.value = ?)", value)
      end
    }
    scope :filter_by_outbound, ->(href) {
      where(Ahoy::Event.outbound_clicks.where(Ahoy::Event.property(:href).eq(href))
        .where(Ahoy::Event.arel_table[:visit_id].eq(arel_table[:ahoy_visit_id])).arel.exists)
    }
    scope :activated, -> { where(activation_exists) }
    scope :filter_by_activation, ->(value) { value == "activated" ? activated : none }

    def self.filtered(filter_params)
      ahoy_filters = filter_params.slice(*AHOY_VISIT_FILTER_KEYS)
      analytics_filters = filter_params.slice(*ANALYTICS_VISIT_FILTER_KEYS)

      scope = joins(:ahoy_visit)
      scope = scope.filter_with(analytics_filters) if analytics_filters.present?
      scope = scope.merge(Ahoy::Visit.filter_with(ahoy_filters)) if ahoy_filters.present?
      scope
    end

    def self.compute_later(ahoy_visit)
      ComputeJob.perform_later(ahoy_visit)
    end

    def self.compute_now(ahoy_visit)
      Computation.new(ahoy_visit).save!
    end

    def self.activation_exists
      Ahoy::Event.activations.where(Ahoy::Event.arel_table[:visit_id].eq(arel_table[:ahoy_visit_id])).select(1).arel.exists
    end
  end
end
