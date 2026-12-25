require "test_helper"

class Identity::MessageTest < ActiveSupport::TestCase
  test "builds the three messages byte for byte as the vectors the firmware checks" do
    assert_equal vectors["register_message"], hex(Identity::Message.register(unit_nonce: vectors["unit_nonce"], server_nonce: vectors["server_nonce"]))
    assert_equal vectors["registration_message"], hex(Identity::Message.registration(**registration_fields))
    assert_equal vectors["unlock_message"], hex(Identity::Message.unlock(**unlock_fields))
  end

  test "builds the registration of v1 that older firmware signs, and the vectors' signature verifies" do
    message = Identity::Message.registration_v1(**registration_fields.except(:product, :variant, :bluetooth_tag))

    assert_equal vectors["v1_registration_message"], hex(message)
    assert unit_public_key.verify(nil, bytes(vectors["v1_registration_signature"]), message)
    assert_not unit_public_key.verify(nil, bytes(vectors["v1_registration_signature"]), bytes(vectors["registration_message"]))
  end

  test "a development build's registration carries release 0, and its signature is the vectors'" do
    message = Identity::Message.registration(**registration_fields, release: false)

    assert_equal vectors["development_registration_message"], hex(message)
    assert_equal vectors["development_registration_signature"], unit_key.sign(nil, message).unpack1("H*")
  end

  test "builds the attestation byte for byte as the vectors the firmware checks, and the unit's signature verifies" do
    message = Identity::Message.attestation(device_id: vectors["device_id"], public_key: vectors["unit_public_key"],
      server_nonce: vectors["server_nonce"], release: vectors["release"], product: vectors["product"], variant: vectors["variant"],
      version: vectors["version"])

    assert_equal vectors["attestation_message"], hex(message)
    assert_equal vectors["attestation_signature"], unit_key.sign(nil, message).unpack1("H*")
    assert_not unit_public_key.verify(nil, bytes(vectors["attestation_signature"]), bytes(vectors["registration_message"]))
  end

  test "OpenSSL signs the server's two messages as the firmware does, and verifies the unit's" do
    server_key = Identity::ServerKey.current

    assert_equal vectors["register_signature"], server_key.signature_for(bytes(vectors["register_message"]))
    assert_equal vectors["unlock_signature"], server_key.signature_for(bytes(vectors["unlock_message"]))
    assert unit_public_key.verify(nil, bytes(vectors["registration_signature"]), bytes(vectors["registration_message"]))
  end

  test "a signature for one purpose does not verify as another" do
    assert_not unit_public_key.verify(nil, bytes(vectors["registration_signature"]), bytes(vectors["unlock_message"]))
    assert_not server_verifies?(vectors["unlock_signature"], bytes(vectors["register_message"]))
  end

  test "encodes skypost as product byte 2 and deck as variant byte 2 in registration and attestation messages" do
    assert_equal 2, Identity::Message::PRODUCTS.fetch("skypost")
    assert_equal 2, Identity::Message::VARIANTS.fetch("deck")

    registration = Identity::Message.registration(**registration_fields, product: "skypost", variant: "deck")
    attestation = Identity::Message.attestation(device_id: vectors["device_id"], public_key: vectors["unit_public_key"],
      server_nonce: vectors["server_nonce"], release: true, product: "skypost", variant: "deck", version: vectors["version"])

    assert_equal 2, registration.getbyte(registration.bytesize - vectors["version"].bytesize - 4)
    assert_equal 2, registration.getbyte(registration.bytesize - vectors["version"].bytesize - 3)
    assert_equal 2, attestation.getbyte(attestation.bytesize - vectors["version"].bytesize - 2)
    assert_equal 2, attestation.getbyte(attestation.bytesize - vectors["version"].bytesize - 1)
  end

  test "activation.v1.schema.json lists every product and variant Identity::Message signs" do
    schema = JSON.parse(Rails.root.join("../schemas/activation.v1.schema.json").read)
    definitions = schema.fetch("definitions")

    %w[http_registration_request http_statement_request].each do |name|
      properties = definitions.dig(name, "properties")
      assert_equal Identity::Message::PRODUCTS.keys, properties.dig("product", "enum"), name
      assert_equal Identity::Message::VARIANTS.keys, properties.dig("variant", "enum"), name
    end
    assert_equal Identity::Message::VARIANTS.keys, definitions.dig("http_statement_response", "properties", "variant", "enum")
  end

  private
    def registration_fields
      vectors.slice("device_id", "unit_nonce", "server_nonce", "server_key_id", "release", "product", "variant", "bluetooth_tag", "version").symbolize_keys.merge(public_key: vectors["unit_public_key"])
    end

    def unlock_fields
      { device_id: vectors["device_id"], public_key: vectors["unit_public_key"], serial: vectors["serial"], unit_nonce: vectors["unit_nonce"] }
    end

    def unit_public_key = OpenSSL::PKey.new_raw_public_key("ED25519", bytes(vectors["unit_public_key"]))

    def hex(bytes) = bytes.unpack1("H*")

    def bytes(hex) = [ hex ].pack("H*")
end
