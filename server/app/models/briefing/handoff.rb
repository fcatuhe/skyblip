class Briefing::Handoff
  STAGES = %w[install connect setup done].freeze
  TAG = /\A\h{1,4}\z/
  BUILD = /\A\d{1,3}\.\d{1,3}\.\d{1,5}\+\d{1,10}\z/

  attr_reader :product, :tag, :build, :stage, :intent

  def self.from(params)
    if (product = Briefing::Product.find(params[:installed]))
      new(product: product.code, tag: params[:tag].to_s[TAG]&.downcase, build: params[:build].to_s[BUILD],
        stage: params[:stage].to_s.presence_in(STAGES), intent: params[:intent].to_s.presence_in(product.intents))
    end
  end

  def self.code(url) = RQRCode::QRCode.new(url).as_svg(module_size: 6, standalone: true, use_path: true, viewbox: true, color: "000", fill: "fff")

  def initialize(product:, tag: nil, build: nil, stage: nil, intent: nil)
    @product = product
    @tag = tag
    @build = build
    @stage = stage
    @intent = intent
  end

  def to_query = { installed: product, tag:, build:, stage:, intent: }.compact
  alias to_h to_query

  def code(url) = self.class.code(url)
end
