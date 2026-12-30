class Briefing::Product
  attr_reader :code, :name, :variants, :slug_prefix, :group, :photo, :image_class, :boards, :name_hints, :installer_kind

  def self.all = ALL

  def self.codes = all.map(&:code)

  def self.intents = all.flat_map(&:intents).uniq

  def self.find(code) = all.find { it.code == code.to_s }

  def self.of_slug(slug) = all.find { it.slug?(slug) }

  def initialize(code:, name:, variants:, slug_prefix:, group:, image_class:, boards:, name_hints:, installer_kind:, supports:, legacy_slug: nil)
    @code = code
    @name = name
    @variants = variants
    @slug_prefix = slug_prefix
    @group = group
    @photo = code.to_sym
    @image_class = image_class
    @boards = boards
    @name_hints = name_hints
    @installer_kind = installer_kind
    @supports = supports
    @legacy_slug = legacy_slug
  end

  def airborne? = group == "airborne"
  def ground? = group == "ground"

  def requires_activation? = @supports.include?(:activation)
  def supports_pairing? = @supports.include?(:pairing)
  def supports_aircraft? = @supports.include?(:aircraft)
  def supports_station_settings? = @supports.include?(:station_settings)
  def supports_screen_test? = @supports.include?(:screen_test)
  def supports_wifi_ota? = @supports.include?(:wifi_ota)

  def artifact_kinds = [ installer_kind == "uf2" ? "uf2" : "factory", "signed" ]

  def board = boards.first[:code]

  def intents
    [ "install", ("activate" if requires_activation?), ("pair" if supports_pairing?), "configure", "update" ].compact
  end

  def slug?(slug)
    slug = slug.to_s
    slug.match?(/\A#{slug_prefix}-\h{1,8}\z/) ||
      (requires_activation? && slug.match?(/\Aactivate-#{slug_prefix}-\h{4}\z/)) ||
      @legacy_slug&.match?(slug) ||
      false
  end

  def as_json(*)
    {
      code:, name:, variants:, slug_prefix:, group:, photo:, image_class:, boards:, name_hints:, installer_kind:, artifact_kinds:, intents:,
      requires_activation: requires_activation?, supports_pairing: supports_pairing?, supports_aircraft: supports_aircraft?,
      supports_station_settings: supports_station_settings?, supports_screen_test: supports_screen_test?, supports_wifi_ota: supports_wifi_ota?
    }.as_json
  end

  ALL = [
    new(
      code: "go", name: "skyBlip Go", variants: %w[standard plus], slug_prefix: "go", group: "airborne",
      image_class: "d1d4d6655f2b5695ad59f122902c2120",
      boards: [ { code: "t_echo_plus", name: "LilyGO T-Echo", chip: "nrf52840", uf2_board_id: "nRF52840-TEcho", softdevice: "6.1.1", drive: "TECHOBOOT", meshtastic_models: [ 7, 33 ] } ],
      name_hints: { prefixes: [ "skyBlip Go" ], pending_suffix: "skyBlip" },
      installer_kind: "uf2", supports: %i[activation pairing aircraft screen_test], legacy_slug: /\Aactivate-\h{4}\z/
    ),
    new(
      code: "bravo", name: "skyBlip Bravo", variants: %w[standard], slug_prefix: "bravo", group: "airborne",
      image_class: "46d97790da405396a354779456a09465",
      boards: [ { code: "meshtracker_x1", name: "Seeed MeshTracker X1", chip: "nrf52840", uf2_board_id: "nRF52840-MeshTracker-X1", softdevice: "7.3.0", drive: "X1", meshtastic_models: [ 128 ] } ],
      name_hints: { prefixes: [ "skyBlip Bravo" ], pending_suffix: nil },
      installer_kind: "uf2", supports: %i[pairing aircraft]
    ),
    new(
      code: "skypost", name: "skyPost", variants: %w[deck], slug_prefix: "post", group: "ground",
      image_class: "0545ac4c7bfa5292a1b3e0690ec49dda",
      boards: [ { code: "t_beam_supreme", name: "LilyGO T-Beam Supreme", chip: "esp32s3", chip_id: 9, flash_bytes: 0x800000, factory_bytes: 0x320000, meshtastic_models: [ 12 ] } ],
      name_hints: { prefixes: [ "skyPost" ], pending_suffix: "skyPost" },
      installer_kind: "esp_rom", supports: %i[activation station_settings wifi_ota]
    )
  ].freeze
end
