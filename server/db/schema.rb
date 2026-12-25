# This file is auto-generated from the current state of the database. Instead
# of editing this file, please use the migrations feature of Active Record to
# incrementally modify your database, and then regenerate this schema definition.
#
# This file is the source Rails uses to define your schema when running `bin/rails
# db:schema:load`. When creating a new database, `bin/rails db:schema:load` tends to
# be faster and is potentially less error prone than running all of your
# migrations from scratch. Old migrations may fail to apply correctly if those
# migrations use external dependencies or application code.
#
# It's strongly recommended that you check this file into your version control system.

ActiveRecord::Schema[8.1].define(version: 2026_12_25_140802) do
  create_table "activation_caps", force: :cascade do |t|
    t.integer "new_units_per_day", default: 50, null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.integer "new_units_per_network_per_day", default: 5, null: false
    t.integer "reported_units_per_day", default: 100, null: false
    t.integer "reported_units_per_network_per_day", default: 20, null: false
    t.check_constraint "new_units_per_day > 0", name: "activation_caps_new_units_positive"
    t.check_constraint "new_units_per_network_per_day > 0", name: "activation_caps_new_units_per_network_positive"
    t.check_constraint "reported_units_per_day > 0", name: "activation_caps_reported_units_positive"
    t.check_constraint "reported_units_per_network_per_day > 0", name: "activation_caps_reported_units_per_network_positive"
  end

  create_table "activation_challenges", force: :cascade do |t|
    t.string "server_nonce", null: false
    t.string "unit_nonce", null: false
    t.string "server_key_id", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["created_at"], name: "index_activation_challenges_on_created_at"
    t.index ["server_nonce"], name: "index_activation_challenges_on_server_nonce", unique: true
  end

  create_table "attestation_challenges", force: :cascade do |t|
    t.string "server_nonce", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["created_at"], name: "index_attestation_challenges_on_created_at"
    t.index ["server_nonce"], name: "index_attestation_challenges_on_server_nonce", unique: true
  end

  create_table "oauth_clients", force: :cascade do |t|
    t.string "document_url", null: false
    t.string "name", null: false
    t.string "client_uri"
    t.json "redirect_uris", null: false
    t.datetime "fetched_at", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.datetime "expires_at"
    t.index ["document_url"], name: "index_oauth_clients_on_document_url", unique: true
  end

  create_table "oauth_codes", force: :cascade do |t|
    t.integer "grant_id", null: false
    t.string "digest", null: false
    t.string "code_challenge", null: false
    t.string "redirect_uri", null: false
    t.datetime "expires_at", null: false
    t.datetime "redeemed_at"
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["digest"], name: "index_oauth_codes_on_digest", unique: true
    t.index ["expires_at"], name: "index_oauth_codes_on_expires_at"
    t.index ["grant_id"], name: "index_oauth_codes_on_grant_id"
  end

  create_table "oauth_grants", force: :cascade do |t|
    t.integer "user_id", null: false
    t.integer "client_id", null: false
    t.string "scope", null: false
    t.string "resource", null: false
    t.datetime "approved_at", null: false
    t.datetime "last_used_at"
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["approved_at"], name: "index_oauth_grants_on_approved_at"
    t.index ["client_id"], name: "index_oauth_grants_on_client_id"
    t.index ["user_id", "client_id"], name: "index_oauth_grants_on_user_id_and_client_id", unique: true
  end

  create_table "oauth_tokens", force: :cascade do |t|
    t.integer "grant_id", null: false
    t.string "kind", null: false
    t.string "digest", null: false
    t.datetime "expires_at", null: false
    t.datetime "spent_at"
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["digest"], name: "index_oauth_tokens_on_digest", unique: true
    t.index ["expires_at"], name: "index_oauth_tokens_on_expires_at"
    t.index ["grant_id"], name: "index_oauth_tokens_on_grant_id"
  end

  create_table "presentation_styles", force: :cascade do |t|
    t.text "css", default: "", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
  end

  create_table "presentation_translations", force: :cascade do |t|
    t.integer "presentation_id", null: false
    t.string "locale", null: false
    t.string "title", null: false
    t.text "body", default: "", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["presentation_id", "locale"], name: "index_presentation_translations_on_presentation_id_and_locale", unique: true
    t.index ["presentation_id"], name: "index_presentation_translations_on_presentation_id"
  end

  create_table "presentations", force: :cascade do |t|
    t.string "token", null: false
    t.text "css", default: "", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["token"], name: "index_presentations_on_token", unique: true
  end

  create_table "sessions", force: :cascade do |t|
    t.integer "user_id", null: false
    t.string "ip_address"
    t.string "user_agent"
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["user_id"], name: "index_sessions_on_user_id"
  end

  create_table "unit_firmwares", force: :cascade do |t|
    t.integer "unit_id", null: false
    t.string "version", null: false
    t.boolean "release", null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.string "source", null: false
    t.string "variant"
    t.string "from_version"
    t.integer "lasted_ms"
    t.string "track"
    t.string "bootloader"
    t.datetime "read_at"
    t.index ["unit_id", "created_at"], name: "index_unit_firmwares_on_unit_id_and_created_at"
  end

  create_table "unit_keys", force: :cascade do |t|
    t.integer "unit_id", null: false
    t.string "public_key", null: false
    t.string "status", null: false
    t.string "version"
    t.string "server_key_id"
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.boolean "release"
    t.index ["public_key"], name: "index_unit_keys_on_public_key"
    t.index ["unit_id", "public_key"], name: "index_unit_keys_on_unit_id_and_public_key", unique: true
    t.index ["unit_id"], name: "index_unit_keys_on_unit_id_active", unique: true, where: "status = 'active'"
  end

  create_table "units", force: :cascade do |t|
    t.string "device_id", null: false
    t.integer "serial"
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.string "product"
    t.string "variant"
    t.integer "bluetooth_tag"
    t.datetime "activated_at"
    t.string "channel"
    t.string "channel_from"
    t.string "panel"
    t.json "panel_vcoms", default: [], null: false
    t.integer "paired_tag"
    t.string "pairing_source"
    t.datetime "pairing_seen_at"
    t.datetime "channel_seen_at"
    t.index ["activated_at"], name: "index_units_on_activated_at"
    t.index ["device_id"], name: "index_units_on_device_id", unique: true
    t.index ["paired_tag"], name: "index_units_on_paired_tag"
    t.index ["panel"], name: "index_units_on_panel"
    t.index ["product", "bluetooth_tag"], name: "index_units_on_product_and_bluetooth_tag"
    t.index ["serial"], name: "index_units_on_serial", unique: true
    t.check_constraint "paired_tag BETWEEN 0 AND 65535", name: "units_paired_tag_is_a_tag"
    t.check_constraint "serial BETWEEN 1 AND 65535", name: "units_serial_from_one"
  end

  create_table "users", force: :cascade do |t|
    t.string "first_name", null: false
    t.string "last_name", null: false
    t.string "email", null: false
    t.string "password_digest", null: false
    t.integer "role", default: 0, null: false
    t.datetime "created_at", null: false
    t.datetime "updated_at", null: false
    t.index ["email"], name: "index_users_on_email", unique: true
  end

  add_foreign_key "oauth_codes", "oauth_grants", column: "grant_id", on_delete: :cascade
  add_foreign_key "oauth_grants", "oauth_clients", column: "client_id"
  add_foreign_key "oauth_grants", "users"
  add_foreign_key "oauth_tokens", "oauth_grants", column: "grant_id", on_delete: :cascade
  add_foreign_key "presentation_translations", "presentations", on_delete: :cascade
  add_foreign_key "sessions", "users"
  add_foreign_key "unit_firmwares", "units"
  add_foreign_key "unit_keys", "units"
end
