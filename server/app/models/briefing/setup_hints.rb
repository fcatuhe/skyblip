class Briefing::SetupHints
  PARAMS = %i[product for channel intent installed tag build stage].freeze
  PARTNER = /\A(?:go|bravo)-\h{1,8}\z/
  CHANNELS = %w[beta development].freeze

  attr_reader :product, :partner, :channel, :intent, :handoff

  def self.from_params(params)
    named = Briefing::Product.find(params[:product])
    handoff = Briefing::Handoff.from(params)
    handoff = nil if named && handoff && handoff.product != named.code
    new(product: named, partner: params[:for], channel: params[:channel], intent: params[:intent], handoff:)
  end

  def self.station_path(params) = "/briefing/setup?#{from_params(params.symbolize_keys.merge(product: "skypost")).to_query.to_query}"

  def initialize(product: nil, partner: nil, channel: nil, intent: nil, handoff: nil)
    @handoff = handoff
    @product = product || (Briefing::Product.find(handoff.product) if handoff)
    @partner = partner.to_s[PARTNER]
    @channel = channel.to_s.presence_in(CHANNELS)
    @intent = intent.to_s.presence_in(@product ? @product.intents : Briefing::Product.intents)
  end

  def to_query = { product: product&.code, for: partner, channel:, intent:, **handoff.to_h }.compact
end
