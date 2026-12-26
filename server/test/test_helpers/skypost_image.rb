module SkypostImage
  FACTORY_BYTES = 0x320000
  SLOT_START = 0x20000
  DECK_CLASS = "0545ac4c7bfa5292a1b3e0690ec49dda"
  BOOTED_TRAILER = "77c295f360d2ef7f3552500f2cb67980"

  private
    def factory_image(build)
      bytes = "\xFF".b * FACTORY_BYTES
      bytes.setbyte(0, 0xE9)
      bytes[12, 2] = [ 9 ].pack("v")
      app = signed_app(*build.split(/[.+]/).map(&:to_i))
      bytes[SLOT_START, app.bytesize] = app
      bytes.setbyte(FACTORY_BYTES - 24, 0x01)
      bytes[-16, 16] = [ BOOTED_TRAILER ].pack("H*")
      bytes
    end

    def signed_app(major, minor, revision, number)
      deck_class = [ DECK_CLASS ].pack("H*")
      protected_area = [ 0x6908, 8 + deck_class.bytesize, 0x0075, deck_class.bytesize ].pack("vvvv") + deck_class
      signed_area = [ 0x6907, 8 + 32, 0x0001, 32 ].pack("vvvv") + ("\xB2".b * 32)
      payload = "\xAA".b * 1024
      header = [ 0x96F3B83D, 0, 32, protected_area.bytesize, payload.bytesize, 0, major, minor, revision, number, 0 ].pack("VVvvVVCCvVV")
      header + payload + protected_area + signed_area
    end
end
