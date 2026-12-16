class Ahoy::Visit < AnalyticsRecord
  include Filterable

  self.table_name = "ahoy_visits"

  has_many :events, class_name: "Ahoy::Event", dependent: :delete_all
  has_one :analytics_visit, class_name: "Analytics::Visit", foreign_key: :ahoy_visit_id, dependent: :destroy
  belongs_to :user, optional: true

  scope :expired, -> { where(started_at: ...Rails.configuration.x.retention.ago) }
  scope :activating, ->(unit) { where(id: Ahoy::Event.activating(unit).select(:visit_id)) }

  def self.prune
    expired.in_batches do |visits|
      Ahoy::Event.where(visit_id: visits.select(:id)).delete_all
      Analytics::Visit.where(ahoy_visit_id: visits.select(:id)).delete_all
      visits.delete_all
    end
  end

  scope :filter_by_start_on, ->(value) { where(started_at: value.to_date.beginning_of_day..) }
  scope :filter_by_end_on,   ->(value) { where(started_at: ..value.to_date.end_of_day) }

  { browser: :browser, os: :os, device: :device_type, country: :country, region: :region, city: :city }.each do |name, column|
    scope :"filter_by_#{name}", ->(value) { where(column => value == "unknown" ? [ nil, "" ] : value) }
  end

  scope :filter_by_referrer, ->(value) {
    if value == "Direct"
      where(referring_domain: [ nil, "" ]).where(referrer: [ nil, "" ])
    else
      where(referring_domain: value)
        .or(where(referring_domain: [ nil, "" ]).where(arel_table[:referrer].matches("%#{sanitize_sql_like(value)}%")))
    end
  }
end
