class Capture < CapturesRecord
  include Contents, Scores, ScreenRun

  DEVICE = /\A(?:go|bravo)-\h{1,8}\z/
  BROWSER = /\A[0-9A-HJKMNP-TV-Z]{8}\z/
  MAX_BYTES = 4.megabytes
  DAILY_MAX_COUNT = 50
  DAILY_MAX_BYTES = 100.megabytes

  enum :profile, %w[full power_run flight_run mode_s screen].index_by(&:itself), suffix: true, validate: true

  validates :device, format: { with: DEVICE }
  validates :browser, format: { with: BROWSER }, allow_nil: true
  validates :bytes, numericality: { less_than_or_equal_to: MAX_BYTES }
  validate :reads_as_a_session
  validates :digest, uniqueness: { scope: %i[device browser] }, on: :create, if: :browser?

  before_validation :measure, on: :create
  before_create :keep, :name_panel
  after_create_commit :announce

  scope :expired, -> { where(kept_until: ...Time.current) }
  scope :today, -> { where(created_at: Time.current.all_day) }
  scope :newest_first, -> { order(created_at: :desc) }
  scope :without_body, -> { select(column_names - [ "body" ]) }

  def self.prune = expired.in_batches.delete_all

  def self.daily_cap_reached?(incoming_bytes = 0)
    today.count >= DAILY_MAX_COUNT || today.sum(:bytes) + incoming_bytes > DAILY_MAX_BYTES
  end

  def filename = "#{device}-#{session}.ndjson.gz"

  def store(scores: nil, observations: nil)
    if valid?
      self.class.transaction do
        if self.class.daily_cap_reached?(bytes)
          :daily_cap
        else
          save!(validate: false)
          :created
        end
      end
    elsif (kept = sent_before)&.answer(scores:, observations:)
      kept
    end
  rescue ActiveRecord::RecordNotUnique
    kept = self.class.find_by(device:, browser:, digest:, profile:)
    kept if kept&.answer(scores:, observations:)
  end

  def sent_before
    if errors.attribute_names == [ :digest ] && errors.of_kind?(:digest, :taken)
      Capture.find_by(device:, browser:, digest:, profile:)
    end
  end

  def download(by:)
    Rails.event.notify("capture.downloaded", by_id: by.id, capture_id: id, device:)
    body
  end

  private
    def measure
      self.bytes = body.to_s.bytesize
      self.digest = Digest::SHA256.hexdigest(body.to_s)
    end

    def keep
      self.kept_until = Time.current + lifetime
    end

    def name_panel
      self.panel = Unit.with_slug(device).pick(:panel)
    end

    def lifetime
      full_profile? || mode_s_profile? ? Rails.configuration.x.tracker_lifetime : Rails.configuration.x.retention
    end

    def announce
      Rails.event.notify "capture.received", device:, capture_id: id, profile:, session:, records:, bytes:, firmware:, **{ panel:, scores:, observations:, screen_outcome:, screen_reached: }.compact
    end
end
