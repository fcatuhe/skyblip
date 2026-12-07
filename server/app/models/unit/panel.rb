class Unit::Panel
  BYTES = /\A\h{42}\z/
  VCOM_BYTE = 1
  REGISTER_2E_BYTE = 11
  CAFE = "cafe"

  LOTS = {
    "ff00ffffffffffffffffff00000000000000000000" => "OC1",
    "0000000000ff400000000100000000000000000000" => "D67/1942",
    "000000ff000040010000000005009a00553537140c" => "D67/2118",
    "000000ff0000400100000000000000000000000000" => "D67/2129",
    "000000000000000000000000000000000000000000" => "DEPG0150",
    "000040201000400300000000000000000000000000" => "M1"
  }.freeze

  attr_reader :id, :vcom

  def initialize(bytes)
    hex = bytes.downcase
    @vcom = hex[VCOM_BYTE * 2, 2]
    @id = hex.dup.tap { it[VCOM_BYTE * 2, 2] = "00" }
  end

  def lot
    LOTS.fetch(id) { id[REGISTER_2E_BYTE * 2, CAFE.size] == CAFE ? "CAFE" : "UNLISTED" }
  end
end
