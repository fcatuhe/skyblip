export const LINK_REGISTRY = Object.freeze({
  "title": "skyBlip companion link registry (v1)",
  "frames": [
    {
      "command": "acknowledgement",
      "code": 0,
      "endpoint": "config",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "acknowledge",
          "number": 1,
          "type": "boolean",
          "required": true
        },
        {
          "name": "pending",
          "number": 2,
          "type": "boolean"
        },
        {
          "name": "reason",
          "number": 3,
          "type": "enum",
          "enum": "reason"
        },
        {
          "name": "by",
          "number": 4,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "get",
      "code": 1,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        }
      ]
    },
    {
      "command": "config",
      "code": 2,
      "endpoint": "config",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "version",
          "number": 1,
          "type": "unsigned"
        },
        {
          "name": "address",
          "number": 2,
          "type": "unsigned"
        },
        {
          "name": "address_mapping_table",
          "number": 3,
          "type": "unsigned"
        },
        {
          "name": "aircraft_type",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "units",
          "number": 7,
          "type": "enum",
          "enum": "units"
        },
        {
          "name": "callsign",
          "number": 8,
          "type": "text"
        },
        {
          "name": "battery_offset_mv",
          "number": 9,
          "type": "integer"
        },
        {
          "name": "frequency_trim_e1_ppm",
          "number": 10,
          "type": "integer"
        },
        {
          "name": "aircraft_address",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "alarm",
          "number": 12,
          "type": "enum",
          "enum": "alarm"
        },
        {
          "name": "alarm_from_go",
          "number": 13,
          "type": "boolean"
        },
        {
          "name": "annunciator_fitted",
          "number": 14,
          "type": "boolean"
        },
        {
          "name": "paired_tag",
          "number": 15,
          "type": "unsigned"
        },
        {
          "name": "flarm_id",
          "number": 16,
          "type": "unsigned"
        },
        {
          "name": "panel_drive",
          "number": 17,
          "type": "enum",
          "enum": "panel_drive"
        },
        {
          "name": "power_switch",
          "number": 18,
          "type": "enum",
          "enum": "power_switch"
        },
        {
          "name": "firmware_channel",
          "number": 19,
          "type": "enum",
          "enum": "firmware_channel"
        },
        {
          "name": "firmware_channel_at",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "plot",
          "number": 21,
          "type": "enum",
          "enum": "plot"
        },
        {
          "name": "mode_s",
          "number": 22,
          "type": "boolean"
        },
        {
          "name": "aircraft_count",
          "number": 23,
          "type": "unsigned"
        },
        {
          "name": "aircraft_in_use",
          "number": 24,
          "type": "unsigned"
        },
        {
          "name": "aircraft_revision",
          "number": 25,
          "type": "unsigned"
        },
        {
          "name": "edit_aircraft",
          "number": 26,
          "type": "unsigned"
        },
        {
          "name": "add_aircraft",
          "number": 27,
          "type": "boolean"
        },
        {
          "name": "use_aircraft",
          "number": 28,
          "type": "unsigned"
        },
        {
          "name": "delete_aircraft",
          "number": 29,
          "type": "unsigned"
        },
        {
          "name": "aircraft_used_before",
          "number": 30,
          "type": "unsigned"
        },
        {
          "name": "station_name",
          "number": 31,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "wifi_ssid",
          "number": 32,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "wifi_passphrase",
          "number": 33,
          "type": "text",
          "product": "skypost",
          "write_only": true
        },
        {
          "name": "relay_mode",
          "number": 34,
          "type": "enum",
          "enum": "relay_mode",
          "product": "skypost"
        },
        {
          "name": "feed_source",
          "number": 35,
          "type": "enum",
          "enum": "feed_source",
          "product": "skypost"
        },
        {
          "name": "ogn_host",
          "number": 36,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "ogn_port",
          "number": 37,
          "type": "unsigned",
          "product": "skypost"
        },
        {
          "name": "adsbfi_host",
          "number": 38,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "adsbfi_port",
          "number": 39,
          "type": "unsigned",
          "product": "skypost"
        },
        {
          "name": "antenna_gain_centi_dbd",
          "number": 40,
          "type": "integer",
          "product": "skypost"
        },
        {
          "name": "cable_loss_centi_db",
          "number": 41,
          "type": "integer",
          "product": "skypost"
        }
      ]
    },
    {
      "command": "defaults",
      "code": 3,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "version",
          "number": 1,
          "type": "unsigned"
        },
        {
          "name": "address",
          "number": 2,
          "type": "unsigned"
        },
        {
          "name": "address_mapping_table",
          "number": 3,
          "type": "unsigned"
        },
        {
          "name": "aircraft_type",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "units",
          "number": 7,
          "type": "enum",
          "enum": "units"
        },
        {
          "name": "callsign",
          "number": 8,
          "type": "text"
        },
        {
          "name": "battery_offset_mv",
          "number": 9,
          "type": "integer"
        },
        {
          "name": "frequency_trim_e1_ppm",
          "number": 10,
          "type": "integer"
        },
        {
          "name": "aircraft_address",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "alarm",
          "number": 12,
          "type": "enum",
          "enum": "alarm"
        },
        {
          "name": "alarm_from_go",
          "number": 13,
          "type": "boolean"
        },
        {
          "name": "annunciator_fitted",
          "number": 14,
          "type": "boolean"
        },
        {
          "name": "paired_tag",
          "number": 15,
          "type": "unsigned"
        },
        {
          "name": "flarm_id",
          "number": 16,
          "type": "unsigned"
        },
        {
          "name": "panel_drive",
          "number": 17,
          "type": "enum",
          "enum": "panel_drive"
        },
        {
          "name": "power_switch",
          "number": 18,
          "type": "enum",
          "enum": "power_switch"
        },
        {
          "name": "firmware_channel",
          "number": 19,
          "type": "enum",
          "enum": "firmware_channel"
        },
        {
          "name": "firmware_channel_at",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "plot",
          "number": 21,
          "type": "enum",
          "enum": "plot"
        },
        {
          "name": "mode_s",
          "number": 22,
          "type": "boolean"
        },
        {
          "name": "aircraft_count",
          "number": 23,
          "type": "unsigned"
        },
        {
          "name": "aircraft_in_use",
          "number": 24,
          "type": "unsigned"
        },
        {
          "name": "aircraft_revision",
          "number": 25,
          "type": "unsigned"
        },
        {
          "name": "edit_aircraft",
          "number": 26,
          "type": "unsigned"
        },
        {
          "name": "add_aircraft",
          "number": 27,
          "type": "boolean"
        },
        {
          "name": "use_aircraft",
          "number": 28,
          "type": "unsigned"
        },
        {
          "name": "delete_aircraft",
          "number": 29,
          "type": "unsigned"
        },
        {
          "name": "aircraft_used_before",
          "number": 30,
          "type": "unsigned"
        },
        {
          "name": "station_name",
          "number": 31,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "wifi_ssid",
          "number": 32,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "wifi_passphrase",
          "number": 33,
          "type": "text",
          "product": "skypost",
          "write_only": true
        },
        {
          "name": "relay_mode",
          "number": 34,
          "type": "enum",
          "enum": "relay_mode",
          "product": "skypost"
        },
        {
          "name": "feed_source",
          "number": 35,
          "type": "enum",
          "enum": "feed_source",
          "product": "skypost"
        },
        {
          "name": "ogn_host",
          "number": 36,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "ogn_port",
          "number": 37,
          "type": "unsigned",
          "product": "skypost"
        },
        {
          "name": "adsbfi_host",
          "number": 38,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "adsbfi_port",
          "number": 39,
          "type": "unsigned",
          "product": "skypost"
        },
        {
          "name": "antenna_gain_centi_dbd",
          "number": 40,
          "type": "integer",
          "product": "skypost"
        },
        {
          "name": "cable_loss_centi_db",
          "number": 41,
          "type": "integer",
          "product": "skypost"
        }
      ],
      "keys_of": "config"
    },
    {
      "command": "set",
      "code": 4,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "version",
          "number": 1,
          "type": "unsigned"
        },
        {
          "name": "address",
          "number": 2,
          "type": "unsigned"
        },
        {
          "name": "address_mapping_table",
          "number": 3,
          "type": "unsigned"
        },
        {
          "name": "aircraft_type",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "units",
          "number": 7,
          "type": "enum",
          "enum": "units"
        },
        {
          "name": "callsign",
          "number": 8,
          "type": "text"
        },
        {
          "name": "battery_offset_mv",
          "number": 9,
          "type": "integer"
        },
        {
          "name": "frequency_trim_e1_ppm",
          "number": 10,
          "type": "integer"
        },
        {
          "name": "aircraft_address",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "alarm",
          "number": 12,
          "type": "enum",
          "enum": "alarm"
        },
        {
          "name": "alarm_from_go",
          "number": 13,
          "type": "boolean"
        },
        {
          "name": "annunciator_fitted",
          "number": 14,
          "type": "boolean"
        },
        {
          "name": "paired_tag",
          "number": 15,
          "type": "unsigned"
        },
        {
          "name": "flarm_id",
          "number": 16,
          "type": "unsigned"
        },
        {
          "name": "panel_drive",
          "number": 17,
          "type": "enum",
          "enum": "panel_drive"
        },
        {
          "name": "power_switch",
          "number": 18,
          "type": "enum",
          "enum": "power_switch"
        },
        {
          "name": "firmware_channel",
          "number": 19,
          "type": "enum",
          "enum": "firmware_channel"
        },
        {
          "name": "firmware_channel_at",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "plot",
          "number": 21,
          "type": "enum",
          "enum": "plot"
        },
        {
          "name": "mode_s",
          "number": 22,
          "type": "boolean"
        },
        {
          "name": "aircraft_count",
          "number": 23,
          "type": "unsigned"
        },
        {
          "name": "aircraft_in_use",
          "number": 24,
          "type": "unsigned"
        },
        {
          "name": "aircraft_revision",
          "number": 25,
          "type": "unsigned"
        },
        {
          "name": "edit_aircraft",
          "number": 26,
          "type": "unsigned"
        },
        {
          "name": "add_aircraft",
          "number": 27,
          "type": "boolean"
        },
        {
          "name": "use_aircraft",
          "number": 28,
          "type": "unsigned"
        },
        {
          "name": "delete_aircraft",
          "number": 29,
          "type": "unsigned"
        },
        {
          "name": "aircraft_used_before",
          "number": 30,
          "type": "unsigned"
        },
        {
          "name": "station_name",
          "number": 31,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "wifi_ssid",
          "number": 32,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "wifi_passphrase",
          "number": 33,
          "type": "text",
          "product": "skypost",
          "write_only": true
        },
        {
          "name": "relay_mode",
          "number": 34,
          "type": "enum",
          "enum": "relay_mode",
          "product": "skypost"
        },
        {
          "name": "feed_source",
          "number": 35,
          "type": "enum",
          "enum": "feed_source",
          "product": "skypost"
        },
        {
          "name": "ogn_host",
          "number": 36,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "ogn_port",
          "number": 37,
          "type": "unsigned",
          "product": "skypost"
        },
        {
          "name": "adsbfi_host",
          "number": 38,
          "type": "text",
          "product": "skypost"
        },
        {
          "name": "adsbfi_port",
          "number": 39,
          "type": "unsigned",
          "product": "skypost"
        },
        {
          "name": "antenna_gain_centi_dbd",
          "number": 40,
          "type": "integer",
          "product": "skypost"
        },
        {
          "name": "cable_loss_centi_db",
          "number": 41,
          "type": "integer",
          "product": "skypost"
        }
      ],
      "keys_of": "config"
    },
    {
      "command": "status",
      "code": 5,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "flight",
          "number": 1,
          "type": "enum",
          "enum": "flight",
          "required": true
        },
        {
          "name": "upload",
          "number": 2,
          "type": "boolean",
          "required": true
        },
        {
          "name": "battery_percent",
          "number": 3,
          "type": "unsigned"
        },
        {
          "name": "charging",
          "number": 4,
          "type": "boolean",
          "required": true
        },
        {
          "name": "power_level",
          "number": 5,
          "type": "enum",
          "enum": "power_level",
          "required": true
        },
        {
          "name": "went_dark_flat",
          "number": 6,
          "type": "boolean",
          "required": true
        },
        {
          "name": "bravo",
          "number": 8,
          "type": "enum",
          "enum": "bravo"
        },
        {
          "name": "own_transponder",
          "number": 9,
          "type": "unsigned"
        },
        {
          "name": "own_transponder_callsign",
          "number": 10,
          "type": "text"
        },
        {
          "name": "own_transponder_category",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "no_tx",
          "number": 12,
          "type": "enum",
          "enum": "no_tx"
        },
        {
          "name": "own_flarm",
          "number": 13,
          "type": "unsigned"
        },
        {
          "name": "charged",
          "number": 14,
          "type": "boolean"
        },
        {
          "name": "screen_test",
          "number": 15,
          "type": "enum",
          "enum": "screen_test"
        },
        {
          "name": "aircraft_revision",
          "number": 16,
          "type": "unsigned"
        },
        {
          "name": "screen_reference",
          "number": 17,
          "type": "boolean"
        },
        {
          "name": "screen_drives",
          "number": 18,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "timing",
      "code": 6,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "part",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "more",
          "number": 2,
          "type": "boolean",
          "required": true
        },
        {
          "name": "pps_us",
          "number": 3,
          "type": "unsigned_array"
        },
        {
          "name": "pps_worst_us",
          "number": 4,
          "type": "integer"
        },
        {
          "name": "pps_samples",
          "number": 5,
          "type": "unsigned"
        },
        {
          "name": "dwell_us",
          "number": 6,
          "type": "unsigned_array"
        },
        {
          "name": "dwell_worst_us",
          "number": 7,
          "type": "integer"
        },
        {
          "name": "dwell_samples",
          "number": 8,
          "type": "unsigned"
        },
        {
          "name": "holdover_events",
          "number": 9,
          "type": "unsigned"
        },
        {
          "name": "missed",
          "number": 10,
          "type": "unsigned"
        },
        {
          "name": "refused",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "switch_hop_us",
          "number": 12,
          "type": "unsigned"
        },
        {
          "name": "switch_to_o_band_us",
          "number": 13,
          "type": "unsigned"
        },
        {
          "name": "switch_to_m_band_us",
          "number": 14,
          "type": "unsigned"
        },
        {
          "name": "late_dwells",
          "number": 15,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "flash",
      "code": 7,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "writable",
          "number": 1,
          "type": "boolean",
          "required": true
        },
        {
          "name": "requests",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "writes",
          "number": 3,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "forced",
          "number": 4,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "worst_wait_ms",
          "number": 5,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "pending",
          "number": 6,
          "type": "boolean",
          "required": true
        },
        {
          "name": "budget_ms",
          "number": 7,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "bound_ms",
          "number": 8,
          "type": "unsigned",
          "required": true
        }
      ]
    },
    {
      "command": "radio",
      "code": 8,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "group",
          "number": 1,
          "type": "enum",
          "enum": "group",
          "required": true
        },
        {
          "name": "part",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "more",
          "number": 3,
          "type": "boolean",
          "required": true
        },
        {
          "name": "uptime_s",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "reset",
          "number": 5,
          "type": "enum",
          "enum": "reset"
        },
        {
          "name": "link_drops",
          "number": 6,
          "type": "unsigned"
        },
        {
          "name": "noise_dbm",
          "number": 7,
          "type": "integer"
        },
        {
          "name": "duty_permille",
          "number": 8,
          "type": "unsigned"
        },
        {
          "name": "rx_ok",
          "number": 9,
          "type": "unsigned"
        },
        {
          "name": "rx_bad",
          "number": 10,
          "type": "unsigned"
        },
        {
          "name": "rx_wait",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "rx_type",
          "number": 12,
          "type": "unsigned"
        },
        {
          "name": "rx_unframed",
          "number": 13,
          "type": "unsigned"
        },
        {
          "name": "rx_miskeyed",
          "number": 14,
          "type": "unsigned"
        },
        {
          "name": "rx_noise",
          "number": 15,
          "type": "unsigned"
        },
        {
          "name": "rx_named",
          "number": 16,
          "type": "unsigned"
        },
        {
          "name": "tx_ok",
          "number": 17,
          "type": "unsigned"
        },
        {
          "name": "tx_lost",
          "number": 18,
          "type": "unsigned"
        },
        {
          "name": "tx_named",
          "number": 19,
          "type": "unsigned"
        },
        {
          "name": "tx_keyed_us",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "tx_span_us",
          "number": 21,
          "type": "unsigned"
        },
        {
          "name": "range_refused",
          "number": 22,
          "type": "unsigned"
        },
        {
          "name": "dio1_armed",
          "number": 23,
          "type": "boolean"
        },
        {
          "name": "dio1_edges",
          "number": 24,
          "type": "unsigned"
        },
        {
          "name": "dio1_missed",
          "number": 25,
          "type": "unsigned"
        },
        {
          "name": "tracked",
          "number": 26,
          "type": "unsigned"
        },
        {
          "name": "alarm",
          "number": 27,
          "type": "unsigned"
        },
        {
          "name": "fixes",
          "number": 28,
          "type": "unsigned"
        },
        {
          "name": "valid",
          "number": 29,
          "type": "boolean"
        },
        {
          "name": "baud",
          "number": 30,
          "type": "unsigned"
        },
        {
          "name": "config",
          "number": 31,
          "type": "enum",
          "enum": "gnss_config"
        },
        {
          "name": "raises",
          "number": 32,
          "type": "unsigned"
        },
        {
          "name": "raise_fallbacks",
          "number": 33,
          "type": "unsigned"
        },
        {
          "name": "solution_phase_ms",
          "number": 34,
          "type": "unsigned"
        },
        {
          "name": "overruns",
          "number": 35,
          "type": "unsigned"
        },
        {
          "name": "identified",
          "number": 36,
          "type": "boolean"
        },
        {
          "name": "firmware",
          "number": 37,
          "type": "text"
        },
        {
          "name": "reject",
          "number": 38,
          "type": "enum",
          "enum": "reject"
        },
        {
          "name": "rejected",
          "number": 39,
          "type": "unsigned"
        },
        {
          "name": "residual_m",
          "number": 40,
          "type": "unsigned"
        },
        {
          "name": "cell_mv",
          "number": 41,
          "type": "unsigned"
        },
        {
          "name": "percent",
          "number": 42,
          "type": "unsigned"
        },
        {
          "name": "battery_valid",
          "number": 43,
          "type": "boolean"
        },
        {
          "name": "charging",
          "number": 44,
          "type": "boolean"
        },
        {
          "name": "power_level",
          "number": 45,
          "type": "enum",
          "enum": "power_level"
        },
        {
          "name": "supply_warnings",
          "number": 46,
          "type": "unsigned"
        },
        {
          "name": "implausible",
          "number": 47,
          "type": "unsigned"
        },
        {
          "name": "die_temperature_c",
          "number": 48,
          "type": "integer"
        },
        {
          "name": "charge",
          "number": 49,
          "type": "enum",
          "enum": "charge"
        },
        {
          "name": "charge_warnings",
          "number": 50,
          "type": "unsigned"
        },
        {
          "name": "frames",
          "number": 51,
          "type": "unsigned"
        },
        {
          "name": "frame_rate_hz",
          "number": 52,
          "type": "unsigned"
        },
        {
          "name": "dropped",
          "number": 54,
          "type": "unsigned"
        },
        {
          "name": "rearms",
          "number": 55,
          "type": "unsigned"
        },
        {
          "name": "resets",
          "number": 56,
          "type": "unsigned"
        },
        {
          "name": "command_errors",
          "number": 57,
          "type": "unsigned"
        },
        {
          "name": "errors",
          "number": 58,
          "type": "unsigned"
        },
        {
          "name": "rssi_dbm",
          "number": 59,
          "type": "unsigned_array"
        },
        {
          "name": "crc",
          "number": 60,
          "type": "unsigned"
        },
        {
          "name": "unsupported",
          "number": 61,
          "type": "unsigned"
        },
        {
          "name": "folded",
          "number": 62,
          "type": "unsigned"
        },
        {
          "name": "aircraft",
          "number": 63,
          "type": "unsigned"
        },
        {
          "name": "tx_held_for_b5",
          "number": 64,
          "type": "unsigned"
        },
        {
          "name": "rx_status",
          "number": 65,
          "type": "unsigned"
        },
        {
          "name": "uplink_stale",
          "number": 66,
          "type": "unsigned"
        },
        {
          "name": "tx_given_up",
          "number": 67,
          "type": "unsigned"
        },
        {
          "name": "tx_deferred",
          "number": 68,
          "type": "unsigned"
        },
        {
          "name": "tx_forced",
          "number": 69,
          "type": "unsigned"
        },
        {
          "name": "tx_busy_missed",
          "number": 70,
          "type": "unsigned"
        },
        {
          "name": "armed",
          "number": 71,
          "type": "boolean"
        },
        {
          "name": "profile",
          "number": 72,
          "type": "enum",
          "enum": "capture_profile"
        },
        {
          "name": "session",
          "number": 73,
          "type": "unsigned"
        },
        {
          "name": "records",
          "number": 74,
          "type": "unsigned"
        },
        {
          "name": "records_dropped",
          "number": 75,
          "type": "unsigned"
        },
        {
          "name": "sectors",
          "number": 76,
          "type": "unsigned"
        },
        {
          "name": "keeps_s",
          "number": 77,
          "type": "unsigned"
        },
        {
          "name": "takes_sectors",
          "number": 78,
          "type": "unsigned"
        },
        {
          "name": "evicts_flights",
          "number": 79,
          "type": "unsigned"
        },
        {
          "name": "keeps_full_s",
          "number": 80,
          "type": "unsigned"
        },
        {
          "name": "keeps_power_run_s",
          "number": 81,
          "type": "unsigned"
        },
        {
          "name": "uplink_frames",
          "number": 82,
          "type": "unsigned"
        },
        {
          "name": "uplink_bad",
          "number": 83,
          "type": "unsigned"
        },
        {
          "name": "uplink_targets",
          "number": 84,
          "type": "unsigned"
        },
        {
          "name": "formats",
          "number": 85,
          "type": "unsigned_array"
        },
        {
          "name": "transponders",
          "number": 86,
          "type": "unsigned"
        },
        {
          "name": "mode_s",
          "number": 87,
          "type": "unsigned"
        },
        {
          "name": "mode_s_altitude",
          "number": 88,
          "type": "unsigned"
        },
        {
          "name": "unmatched",
          "number": 89,
          "type": "unsigned"
        },
        {
          "name": "tx_held_for_fix",
          "number": 90,
          "type": "unsigned"
        },
        {
          "name": "tx_redrawn_for_fix",
          "number": 91,
          "type": "unsigned"
        },
        {
          "name": "receiver_recoveries",
          "number": 92,
          "type": "unsigned"
        },
        {
          "name": "link_drop_reason",
          "number": 94,
          "type": "unsigned"
        },
        {
          "name": "no_tx",
          "number": 95,
          "type": "enum",
          "enum": "no_tx"
        },
        {
          "name": "irq_armed",
          "number": 96,
          "type": "boolean"
        },
        {
          "name": "failed_writes",
          "number": 97,
          "type": "unsigned"
        },
        {
          "name": "receiver_band",
          "number": 98,
          "type": "enum",
          "enum": "gnss_band"
        },
        {
          "name": "keeps_mode_s_s",
          "number": 99,
          "type": "unsigned"
        }
      ],
      "keys_of": "diagnostics"
    },
    {
      "command": "diagnostics",
      "code": 9,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "group",
          "number": 1,
          "type": "enum",
          "enum": "group",
          "required": true
        },
        {
          "name": "part",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "more",
          "number": 3,
          "type": "boolean",
          "required": true
        },
        {
          "name": "uptime_s",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "reset",
          "number": 5,
          "type": "enum",
          "enum": "reset"
        },
        {
          "name": "link_drops",
          "number": 6,
          "type": "unsigned"
        },
        {
          "name": "noise_dbm",
          "number": 7,
          "type": "integer"
        },
        {
          "name": "duty_permille",
          "number": 8,
          "type": "unsigned"
        },
        {
          "name": "rx_ok",
          "number": 9,
          "type": "unsigned"
        },
        {
          "name": "rx_bad",
          "number": 10,
          "type": "unsigned"
        },
        {
          "name": "rx_wait",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "rx_type",
          "number": 12,
          "type": "unsigned"
        },
        {
          "name": "rx_unframed",
          "number": 13,
          "type": "unsigned"
        },
        {
          "name": "rx_miskeyed",
          "number": 14,
          "type": "unsigned"
        },
        {
          "name": "rx_noise",
          "number": 15,
          "type": "unsigned"
        },
        {
          "name": "rx_named",
          "number": 16,
          "type": "unsigned"
        },
        {
          "name": "tx_ok",
          "number": 17,
          "type": "unsigned"
        },
        {
          "name": "tx_lost",
          "number": 18,
          "type": "unsigned"
        },
        {
          "name": "tx_named",
          "number": 19,
          "type": "unsigned"
        },
        {
          "name": "tx_keyed_us",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "tx_span_us",
          "number": 21,
          "type": "unsigned"
        },
        {
          "name": "range_refused",
          "number": 22,
          "type": "unsigned"
        },
        {
          "name": "dio1_armed",
          "number": 23,
          "type": "boolean"
        },
        {
          "name": "dio1_edges",
          "number": 24,
          "type": "unsigned"
        },
        {
          "name": "dio1_missed",
          "number": 25,
          "type": "unsigned"
        },
        {
          "name": "tracked",
          "number": 26,
          "type": "unsigned"
        },
        {
          "name": "alarm",
          "number": 27,
          "type": "unsigned"
        },
        {
          "name": "fixes",
          "number": 28,
          "type": "unsigned"
        },
        {
          "name": "valid",
          "number": 29,
          "type": "boolean"
        },
        {
          "name": "baud",
          "number": 30,
          "type": "unsigned"
        },
        {
          "name": "config",
          "number": 31,
          "type": "enum",
          "enum": "gnss_config"
        },
        {
          "name": "raises",
          "number": 32,
          "type": "unsigned"
        },
        {
          "name": "raise_fallbacks",
          "number": 33,
          "type": "unsigned"
        },
        {
          "name": "solution_phase_ms",
          "number": 34,
          "type": "unsigned"
        },
        {
          "name": "overruns",
          "number": 35,
          "type": "unsigned"
        },
        {
          "name": "identified",
          "number": 36,
          "type": "boolean"
        },
        {
          "name": "firmware",
          "number": 37,
          "type": "text"
        },
        {
          "name": "reject",
          "number": 38,
          "type": "enum",
          "enum": "reject"
        },
        {
          "name": "rejected",
          "number": 39,
          "type": "unsigned"
        },
        {
          "name": "residual_m",
          "number": 40,
          "type": "unsigned"
        },
        {
          "name": "cell_mv",
          "number": 41,
          "type": "unsigned"
        },
        {
          "name": "percent",
          "number": 42,
          "type": "unsigned"
        },
        {
          "name": "battery_valid",
          "number": 43,
          "type": "boolean"
        },
        {
          "name": "charging",
          "number": 44,
          "type": "boolean"
        },
        {
          "name": "power_level",
          "number": 45,
          "type": "enum",
          "enum": "power_level"
        },
        {
          "name": "supply_warnings",
          "number": 46,
          "type": "unsigned"
        },
        {
          "name": "implausible",
          "number": 47,
          "type": "unsigned"
        },
        {
          "name": "die_temperature_c",
          "number": 48,
          "type": "integer"
        },
        {
          "name": "charge",
          "number": 49,
          "type": "enum",
          "enum": "charge"
        },
        {
          "name": "charge_warnings",
          "number": 50,
          "type": "unsigned"
        },
        {
          "name": "frames",
          "number": 51,
          "type": "unsigned"
        },
        {
          "name": "frame_rate_hz",
          "number": 52,
          "type": "unsigned"
        },
        {
          "name": "dropped",
          "number": 54,
          "type": "unsigned"
        },
        {
          "name": "rearms",
          "number": 55,
          "type": "unsigned"
        },
        {
          "name": "resets",
          "number": 56,
          "type": "unsigned"
        },
        {
          "name": "command_errors",
          "number": 57,
          "type": "unsigned"
        },
        {
          "name": "errors",
          "number": 58,
          "type": "unsigned"
        },
        {
          "name": "rssi_dbm",
          "number": 59,
          "type": "unsigned_array"
        },
        {
          "name": "crc",
          "number": 60,
          "type": "unsigned"
        },
        {
          "name": "unsupported",
          "number": 61,
          "type": "unsigned"
        },
        {
          "name": "folded",
          "number": 62,
          "type": "unsigned"
        },
        {
          "name": "aircraft",
          "number": 63,
          "type": "unsigned"
        },
        {
          "name": "tx_held_for_b5",
          "number": 64,
          "type": "unsigned"
        },
        {
          "name": "rx_status",
          "number": 65,
          "type": "unsigned"
        },
        {
          "name": "uplink_stale",
          "number": 66,
          "type": "unsigned"
        },
        {
          "name": "tx_given_up",
          "number": 67,
          "type": "unsigned"
        },
        {
          "name": "tx_deferred",
          "number": 68,
          "type": "unsigned"
        },
        {
          "name": "tx_forced",
          "number": 69,
          "type": "unsigned"
        },
        {
          "name": "tx_busy_missed",
          "number": 70,
          "type": "unsigned"
        },
        {
          "name": "armed",
          "number": 71,
          "type": "boolean"
        },
        {
          "name": "profile",
          "number": 72,
          "type": "enum",
          "enum": "capture_profile"
        },
        {
          "name": "session",
          "number": 73,
          "type": "unsigned"
        },
        {
          "name": "records",
          "number": 74,
          "type": "unsigned"
        },
        {
          "name": "records_dropped",
          "number": 75,
          "type": "unsigned"
        },
        {
          "name": "sectors",
          "number": 76,
          "type": "unsigned"
        },
        {
          "name": "keeps_s",
          "number": 77,
          "type": "unsigned"
        },
        {
          "name": "takes_sectors",
          "number": 78,
          "type": "unsigned"
        },
        {
          "name": "evicts_flights",
          "number": 79,
          "type": "unsigned"
        },
        {
          "name": "keeps_full_s",
          "number": 80,
          "type": "unsigned"
        },
        {
          "name": "keeps_power_run_s",
          "number": 81,
          "type": "unsigned"
        },
        {
          "name": "uplink_frames",
          "number": 82,
          "type": "unsigned"
        },
        {
          "name": "uplink_bad",
          "number": 83,
          "type": "unsigned"
        },
        {
          "name": "uplink_targets",
          "number": 84,
          "type": "unsigned"
        },
        {
          "name": "formats",
          "number": 85,
          "type": "unsigned_array"
        },
        {
          "name": "transponders",
          "number": 86,
          "type": "unsigned"
        },
        {
          "name": "mode_s",
          "number": 87,
          "type": "unsigned"
        },
        {
          "name": "mode_s_altitude",
          "number": 88,
          "type": "unsigned"
        },
        {
          "name": "unmatched",
          "number": 89,
          "type": "unsigned"
        },
        {
          "name": "tx_held_for_fix",
          "number": 90,
          "type": "unsigned"
        },
        {
          "name": "tx_redrawn_for_fix",
          "number": 91,
          "type": "unsigned"
        },
        {
          "name": "receiver_recoveries",
          "number": 92,
          "type": "unsigned"
        },
        {
          "name": "link_drop_reason",
          "number": 94,
          "type": "unsigned"
        },
        {
          "name": "no_tx",
          "number": 95,
          "type": "enum",
          "enum": "no_tx"
        },
        {
          "name": "irq_armed",
          "number": 96,
          "type": "boolean"
        },
        {
          "name": "failed_writes",
          "number": 97,
          "type": "unsigned"
        },
        {
          "name": "receiver_band",
          "number": 98,
          "type": "enum",
          "enum": "gnss_band"
        },
        {
          "name": "keeps_mode_s_s",
          "number": 99,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "update",
      "code": 10,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "image",
          "number": 1,
          "type": "enum",
          "enum": "image",
          "required": true
        },
        {
          "name": "from",
          "number": 2,
          "type": "text"
        },
        {
          "name": "to",
          "number": 3,
          "type": "text"
        },
        {
          "name": "settings",
          "number": 4,
          "type": "enum",
          "enum": "settings_fallback"
        },
        {
          "name": "swap_powered",
          "number": 5,
          "type": "boolean",
          "required": true
        },
        {
          "name": "imu",
          "number": 6,
          "type": "enum",
          "enum": "hub_image",
          "required": true
        },
        {
          "name": "imu_digest",
          "number": 7,
          "type": "bytes",
          "bytes": 8
        },
        {
          "name": "downgrade",
          "number": 8,
          "type": "boolean"
        },
        {
          "name": "key",
          "number": 9,
          "type": "bytes",
          "bytes": 4
        },
        {
          "name": "bootloader_keys",
          "number": 11,
          "type": "bytes"
        },
        {
          "name": "panel",
          "number": 12,
          "type": "bytes",
          "bytes": 21
        }
      ]
    },
    {
      "command": "dfu",
      "code": 11,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "version",
          "number": 1,
          "type": "text",
          "required": true
        }
      ]
    },
    {
      "command": "recovery",
      "code": 12,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        }
      ]
    },
    {
      "command": "power_off",
      "code": 13,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        }
      ]
    },
    {
      "command": "challenge",
      "code": 14,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "nonce",
          "number": 1,
          "type": "bytes",
          "bytes": 16,
          "required": true
        },
        {
          "name": "server_key_id",
          "number": 2,
          "type": "bytes",
          "bytes": 4,
          "required": true
        }
      ]
    },
    {
      "command": "register",
      "code": 15,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "server_nonce",
          "number": 1,
          "type": "bytes",
          "bytes": 16,
          "required": true
        },
        {
          "name": "signature",
          "number": 2,
          "type": "bytes",
          "bytes": 64,
          "required": true
        }
      ]
    },
    {
      "command": "registration",
      "code": 16,
      "endpoint": "config",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "device_id",
          "number": 1,
          "type": "bytes",
          "bytes": 8,
          "required": true
        },
        {
          "name": "public_key",
          "number": 2,
          "type": "bytes",
          "bytes": 32,
          "required": true
        },
        {
          "name": "version",
          "number": 3,
          "type": "text",
          "required": true
        },
        {
          "name": "server_key_id",
          "number": 4,
          "type": "bytes",
          "bytes": 4,
          "required": true
        },
        {
          "name": "release",
          "number": 5,
          "type": "boolean",
          "required": true
        },
        {
          "name": "signature",
          "number": 6,
          "type": "bytes",
          "bytes": 64,
          "required": true
        },
        {
          "name": "product",
          "number": 7,
          "type": "enum",
          "enum": "product",
          "required": true
        },
        {
          "name": "variant",
          "number": 8,
          "type": "enum",
          "enum": "variant",
          "required": true
        },
        {
          "name": "bluetooth_tag",
          "number": 9,
          "type": "unsigned",
          "required": true
        }
      ]
    },
    {
      "command": "unlock",
      "code": 17,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "serial",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "signature",
          "number": 2,
          "type": "bytes",
          "bytes": 64,
          "required": true
        }
      ]
    },
    {
      "command": "list",
      "code": 18,
      "endpoint": "log",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "log",
          "number": 1,
          "type": "enum",
          "enum": "log"
        },
        {
          "name": "index",
          "number": 2,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "read",
      "code": 19,
      "endpoint": "log",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "log",
          "number": 1,
          "type": "enum",
          "enum": "log"
        },
        {
          "name": "session",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "from",
          "number": 3,
          "type": "unsigned"
        },
        {
          "name": "count",
          "number": 4,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "erase",
      "code": 20,
      "endpoint": "log",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "log",
          "number": 1,
          "type": "enum",
          "enum": "log"
        }
      ]
    },
    {
      "command": "log",
      "code": 21,
      "endpoint": "log",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "log",
          "number": 1,
          "type": "enum",
          "enum": "log"
        },
        {
          "name": "acknowledge",
          "number": 2,
          "type": "boolean",
          "required": true
        },
        {
          "name": "reason",
          "number": 3,
          "type": "enum",
          "enum": "reason"
        },
        {
          "name": "sessions",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "truncated",
          "number": 5,
          "type": "boolean"
        }
      ]
    },
    {
      "command": "session",
      "code": 22,
      "endpoint": "log",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "log",
          "number": 1,
          "type": "enum",
          "enum": "log"
        },
        {
          "name": "index",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "of",
          "number": 3,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "session",
          "number": 4,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "records",
          "number": 5,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "closed",
          "number": 6,
          "type": "boolean",
          "required": true
        },
        {
          "name": "truncated",
          "number": 7,
          "type": "boolean",
          "required": true
        },
        {
          "name": "first",
          "number": 8,
          "type": "unsigned"
        },
        {
          "name": "recording",
          "number": 9,
          "type": "boolean"
        }
      ]
    },
    {
      "command": "chunk",
      "code": 23,
      "endpoint": "log",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "log",
          "number": 1,
          "type": "enum",
          "enum": "log"
        },
        {
          "name": "session",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "from",
          "number": 3,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "ends_session",
          "number": 4,
          "type": "boolean",
          "required": true
        },
        {
          "name": "records",
          "number": 5,
          "type": "bytes",
          "required": true
        }
      ]
    },
    {
      "command": "gnss_cold_start",
      "code": 24,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        }
      ]
    },
    {
      "command": "ownship",
      "code": 25,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "aircraft_type",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "width",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "hot_spot",
          "number": 3,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "rows",
          "number": 4,
          "type": "bytes",
          "required": true
        }
      ]
    },
    {
      "command": "observation",
      "code": 26,
      "endpoint": "peer",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "address",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "boot_epoch",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "sequence",
          "number": 3,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "at_s",
          "number": 4,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "into_ms",
          "number": 5,
          "type": "unsigned"
        },
        {
          "name": "latitude_1e7",
          "number": 6,
          "type": "integer"
        },
        {
          "name": "longitude_1e7",
          "number": 7,
          "type": "integer"
        },
        {
          "name": "altitude_m",
          "number": 8,
          "type": "integer"
        },
        {
          "name": "altitude_age_ms",
          "number": 9,
          "type": "integer"
        },
        {
          "name": "pressure_altitude_ft",
          "number": 10,
          "type": "integer"
        },
        {
          "name": "pressure_altitude_age_ms",
          "number": 11,
          "type": "integer"
        },
        {
          "name": "speed_q",
          "number": 12,
          "type": "unsigned"
        },
        {
          "name": "track_c9",
          "number": 13,
          "type": "unsigned"
        },
        {
          "name": "speed_age_ms",
          "number": 14,
          "type": "integer"
        },
        {
          "name": "climb_e8",
          "number": 15,
          "type": "integer"
        },
        {
          "name": "climb_source",
          "number": 16,
          "type": "enum",
          "enum": "climb_source"
        },
        {
          "name": "climb_age_ms",
          "number": 17,
          "type": "integer"
        },
        {
          "name": "flight_state",
          "number": 18,
          "type": "enum",
          "enum": "flight"
        },
        {
          "name": "flight_state_age_ms",
          "number": 19,
          "type": "integer"
        },
        {
          "name": "aircraft_category",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "adsb_version",
          "number": 21,
          "type": "unsigned"
        },
        {
          "name": "gva",
          "number": 22,
          "type": "unsigned"
        },
        {
          "name": "callsign",
          "number": 23,
          "type": "text"
        },
        {
          "name": "callsign_heard_s",
          "number": 24,
          "type": "unsigned"
        },
        {
          "name": "rssi_dbm",
          "number": 25,
          "type": "integer"
        },
        {
          "name": "address_mapping_table",
          "number": 26,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "health",
      "code": 27,
      "endpoint": "peer",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "protocol_version",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "boot_epoch",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "listening",
          "number": 3,
          "type": "boolean",
          "required": true
        },
        {
          "name": "utc_valid",
          "number": 4,
          "type": "boolean",
          "required": true
        },
        {
          "name": "last_sequence",
          "number": 5,
          "type": "unsigned"
        },
        {
          "name": "aircraft_address_set",
          "number": 6,
          "type": "boolean",
          "required": true
        },
        {
          "name": "export_reference",
          "number": 11,
          "type": "enum",
          "enum": "export_reference",
          "required": true
        },
        {
          "name": "paired",
          "number": 12,
          "type": "boolean",
          "required": true
        },
        {
          "name": "own_transponder",
          "number": 13,
          "type": "unsigned"
        },
        {
          "name": "own_transponder_callsign",
          "number": 14,
          "type": "text"
        },
        {
          "name": "own_transponder_category",
          "number": 15,
          "type": "unsigned"
        },
        {
          "name": "firmware",
          "number": 16,
          "type": "text"
        },
        {
          "name": "battery_percent",
          "number": 17,
          "type": "unsigned"
        },
        {
          "name": "charging",
          "number": 18,
          "type": "boolean",
          "required": true
        },
        {
          "name": "power_level",
          "number": 19,
          "type": "enum",
          "enum": "power_level",
          "required": true
        },
        {
          "name": "frame_rate_hz",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "dismissed_announcement",
          "number": 21,
          "type": "unsigned"
        },
        {
          "name": "gnss_stage",
          "number": 22,
          "type": "enum",
          "enum": "gnss_stage"
        },
        {
          "name": "satellites",
          "number": 23,
          "type": "unsigned"
        },
        {
          "name": "utc_source",
          "number": 24,
          "type": "enum",
          "enum": "utc_source"
        },
        {
          "name": "latitude_1e7",
          "number": 25,
          "type": "integer"
        },
        {
          "name": "longitude_1e7",
          "number": 26,
          "type": "integer"
        },
        {
          "name": "position_age_ms",
          "number": 27,
          "type": "unsigned"
        },
        {
          "name": "altitude_m",
          "number": 28,
          "type": "integer"
        },
        {
          "name": "speed_q",
          "number": 29,
          "type": "unsigned"
        },
        {
          "name": "track_c9",
          "number": 30,
          "type": "unsigned"
        },
        {
          "name": "charged",
          "number": 31,
          "type": "boolean"
        },
        {
          "name": "power_off",
          "number": 32,
          "type": "boolean"
        },
        {
          "name": "utc_s",
          "number": 33,
          "type": "unsigned"
        },
        {
          "name": "altitude_msl_m",
          "number": 34,
          "type": "integer"
        },
        {
          "name": "hdop_e2",
          "number": 35,
          "type": "unsigned"
        },
        {
          "name": "vdop_e2",
          "number": 36,
          "type": "unsigned"
        },
        {
          "name": "flight_state",
          "number": 37,
          "type": "enum",
          "enum": "flight"
        }
      ]
    },
    {
      "command": "peer_claim",
      "code": 28,
      "endpoint": "peer",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "boot_epoch",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "at_s",
          "number": 2,
          "type": "unsigned"
        },
        {
          "name": "into_ms",
          "number": 3,
          "type": "unsigned"
        },
        {
          "name": "latitude_1e7",
          "number": 4,
          "type": "integer"
        },
        {
          "name": "longitude_1e7",
          "number": 5,
          "type": "integer"
        },
        {
          "name": "position_age_ms",
          "number": 6,
          "type": "unsigned"
        },
        {
          "name": "altitude_hae_mm",
          "number": 7,
          "type": "integer"
        },
        {
          "name": "altitude_hae_age_ms",
          "number": 8,
          "type": "unsigned"
        },
        {
          "name": "pressure_altitude_mm",
          "number": 9,
          "type": "integer"
        },
        {
          "name": "pressure_altitude_age_ms",
          "number": 10,
          "type": "unsigned"
        },
        {
          "name": "aircraft_address",
          "number": 11,
          "type": "unsigned"
        },
        {
          "name": "paired",
          "number": 18,
          "type": "boolean",
          "required": true
        },
        {
          "name": "alarm",
          "number": 19,
          "type": "enum",
          "enum": "alarm",
          "required": true
        },
        {
          "name": "announcing",
          "number": 20,
          "type": "enum",
          "enum": "alarm_level",
          "required": true
        },
        {
          "name": "announcement",
          "number": 21,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "undismissed",
          "number": 22,
          "type": "enum",
          "enum": "alarm_level",
          "required": true
        },
        {
          "name": "power_off",
          "number": 23,
          "type": "boolean"
        },
        {
          "name": "backlight_permille",
          "number": 24,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "capture",
      "code": 29,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "profile",
          "number": 1,
          "type": "enum",
          "enum": "capture_profile",
          "required": true
        }
      ]
    },
    {
      "command": "browser_challenge",
      "code": 30,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "nonce",
          "number": 1,
          "type": "bytes",
          "bytes": 16,
          "required": true
        }
      ]
    },
    {
      "command": "trust_browser",
      "code": 31,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "key",
          "number": 1,
          "type": "bytes",
          "bytes": 32,
          "required": true
        },
        {
          "name": "signature",
          "number": 2,
          "type": "bytes",
          "bytes": 64,
          "required": true,
          "signed_over": "skyblip:browser:v1"
        },
        {
          "name": "label",
          "number": 3,
          "type": "text"
        }
      ]
    },
    {
      "command": "browsers",
      "code": 32,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "index",
          "number": 1,
          "type": "unsigned",
          "required": true
        }
      ]
    },
    {
      "command": "browser",
      "code": 33,
      "endpoint": "config",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "index",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "count",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "id",
          "number": 3,
          "type": "bytes",
          "bytes": 8
        },
        {
          "name": "label",
          "number": 4,
          "type": "text"
        }
      ]
    },
    {
      "command": "forget_browser",
      "code": 34,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "id",
          "number": 1,
          "type": "bytes",
          "bytes": 8,
          "required": true
        }
      ]
    },
    {
      "command": "install_report",
      "code": 35,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "check",
          "number": 1,
          "type": "enum",
          "enum": "staged_check"
        },
        {
          "name": "swap",
          "number": 2,
          "type": "enum",
          "enum": "swap_type"
        },
        {
          "name": "request_error",
          "number": 3,
          "type": "integer"
        },
        {
          "name": "boots",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "probation_boots",
          "number": 5,
          "type": "unsigned"
        },
        {
          "name": "proof",
          "number": 6,
          "type": "enum",
          "enum": "proof"
        },
        {
          "name": "reset",
          "number": 7,
          "type": "enum",
          "enum": "reset"
        },
        {
          "name": "landed_check",
          "number": 8,
          "type": "enum",
          "enum": "staged_check"
        },
        {
          "name": "staged_key",
          "number": 9,
          "type": "bytes",
          "bytes": 4
        }
      ]
    },
    {
      "command": "protocols",
      "code": 36,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "adsb_version",
          "number": 1,
          "type": "text"
        },
        {
          "name": "adsl_version",
          "number": 2,
          "type": "text"
        },
        {
          "name": "alptas_version",
          "number": 3,
          "type": "text"
        }
      ]
    },
    {
      "command": "attest",
      "code": 37,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "server_nonce",
          "number": 1,
          "type": "bytes",
          "bytes": 16,
          "required": true
        }
      ]
    },
    {
      "command": "attestation",
      "code": 38,
      "endpoint": "config",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "product",
          "number": 1,
          "type": "enum",
          "enum": "product",
          "required": true
        },
        {
          "name": "variant",
          "number": 2,
          "type": "enum",
          "enum": "variant",
          "required": true
        },
        {
          "name": "version",
          "number": 3,
          "type": "text",
          "required": true
        },
        {
          "name": "release",
          "number": 4,
          "type": "boolean",
          "required": true
        },
        {
          "name": "device_id",
          "number": 5,
          "type": "bytes",
          "bytes": 8,
          "required": true
        },
        {
          "name": "signature",
          "number": 6,
          "type": "bytes",
          "bytes": 64,
          "required": true
        }
      ]
    },
    {
      "command": "identity",
      "code": 39,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "product",
          "number": 1,
          "type": "enum",
          "enum": "product",
          "required": true
        },
        {
          "name": "variant",
          "number": 2,
          "type": "enum",
          "enum": "variant",
          "required": true
        },
        {
          "name": "version",
          "number": 3,
          "type": "text",
          "required": true
        },
        {
          "name": "release",
          "number": 4,
          "type": "boolean",
          "required": true
        },
        {
          "name": "device_id",
          "number": 5,
          "type": "bytes",
          "bytes": 8,
          "required": true
        },
        {
          "name": "bluetooth_tag",
          "number": 6,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "usb_link",
          "number": 7,
          "type": "boolean"
        },
        {
          "name": "capabilities",
          "number": 8,
          "type": "unsigned",
          "bits": "capability"
        }
      ]
    },
    {
      "command": "pair",
      "code": 40,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "tag",
          "number": 1,
          "type": "unsigned",
          "required": true
        }
      ]
    },
    {
      "command": "aircraft_list",
      "code": 41,
      "endpoint": "config",
      "sender": "host",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "index",
          "number": 1,
          "type": "unsigned",
          "required": true
        }
      ]
    },
    {
      "command": "aircraft",
      "code": 42,
      "endpoint": "config",
      "sender": "unit",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "index",
          "number": 1,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "aircraft_count",
          "number": 2,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "aircraft_revision",
          "number": 3,
          "type": "unsigned",
          "required": true
        },
        {
          "name": "aircraft_type",
          "number": 4,
          "type": "unsigned"
        },
        {
          "name": "callsign",
          "number": 5,
          "type": "text"
        },
        {
          "name": "aircraft_address",
          "number": 6,
          "type": "unsigned"
        },
        {
          "name": "flarm_id",
          "number": 7,
          "type": "unsigned"
        }
      ]
    },
    {
      "command": "station_status",
      "code": 43,
      "endpoint": "config",
      "sender": "both",
      "keys": [
        {
          "name": "command",
          "number": 0,
          "type": "enum",
          "enum": "command"
        },
        {
          "name": "relay",
          "number": 1,
          "type": "enum",
          "enum": "station_relay",
          "required": true
        },
        {
          "name": "power_level",
          "number": 2,
          "type": "enum",
          "enum": "power_level"
        },
        {
          "name": "external_power",
          "number": 3,
          "type": "boolean"
        },
        {
          "name": "charging",
          "number": 4,
          "type": "boolean"
        },
        {
          "name": "battery_percent",
          "number": 5,
          "type": "unsigned"
        },
        {
          "name": "wifi",
          "number": 6,
          "type": "enum",
          "enum": "wifi_status"
        },
        {
          "name": "wifi_join_error",
          "number": 7,
          "type": "enum",
          "enum": "wifi_join_error"
        },
        {
          "name": "wifi_rssi_dbm",
          "number": 8,
          "type": "integer"
        },
        {
          "name": "feed_source",
          "number": 9,
          "type": "enum",
          "enum": "feed_source"
        },
        {
          "name": "ogn_connected",
          "number": 10,
          "type": "boolean"
        },
        {
          "name": "adsbfi_connected",
          "number": 11,
          "type": "boolean"
        },
        {
          "name": "feed_error",
          "number": 12,
          "type": "enum",
          "enum": "feed_error"
        },
        {
          "name": "gnss_fix",
          "number": 13,
          "type": "boolean"
        },
        {
          "name": "satellites",
          "number": 14,
          "type": "unsigned"
        },
        {
          "name": "pps_locked",
          "number": 15,
          "type": "boolean"
        },
        {
          "name": "radio_healthy",
          "number": 16,
          "type": "boolean"
        },
        {
          "name": "airtime_left",
          "number": 17,
          "type": "boolean"
        },
        {
          "name": "airtime_permille",
          "number": 18,
          "type": "unsigned"
        },
        {
          "name": "list_fresh",
          "number": 19,
          "type": "boolean"
        },
        {
          "name": "list_age_s",
          "number": 20,
          "type": "unsigned"
        },
        {
          "name": "aircraft_count",
          "number": 21,
          "type": "unsigned"
        },
        {
          "name": "update_stage",
          "number": 22,
          "type": "enum",
          "enum": "station_update"
        },
        {
          "name": "update_progress_percent",
          "number": 23,
          "type": "unsigned"
        },
        {
          "name": "update_checked_s_ago",
          "number": 24,
          "type": "unsigned"
        }
      ]
    }
  ],
  "enums": {
    "reason": {
      "values": [
        {
          "name": "confirm",
          "code": 0
        },
        {
          "name": "confirm_dfu",
          "code": 1
        },
        {
          "name": "confirm_recovery",
          "code": 2
        },
        {
          "name": "confirm_power_off",
          "code": 3
        },
        {
          "name": "confirm_gnss_cold_start",
          "code": 4
        },
        {
          "name": "confirm_erase_log",
          "code": 5
        },
        {
          "name": "confirm_register",
          "code": 6
        },
        {
          "name": "cancelled",
          "code": 7
        },
        {
          "name": "expired",
          "code": 8
        },
        {
          "name": "in_flight",
          "code": 9
        },
        {
          "name": "low_power",
          "code": 10
        },
        {
          "name": "claimed",
          "code": 11
        },
        {
          "name": "no_command",
          "code": 12
        },
        {
          "name": "unknown_command",
          "code": 13
        },
        {
          "name": "no_version",
          "code": 14
        },
        {
          "name": "older",
          "code": 15
        },
        {
          "name": "nothing_staged",
          "code": 16
        },
        {
          "name": "not_approved",
          "code": 17
        },
        {
          "name": "wrong_key",
          "code": 18
        },
        {
          "name": "no_statistics",
          "code": 19
        },
        {
          "name": "install",
          "code": 20
        },
        {
          "name": "dfu",
          "code": 21
        },
        {
          "name": "recovery",
          "code": 22
        },
        {
          "name": "power_off",
          "code": 23
        },
        {
          "name": "erase_log",
          "code": 24
        },
        {
          "name": "gnss_cold_start",
          "code": 25
        },
        {
          "name": "unlock",
          "code": 26
        },
        {
          "name": "keyless",
          "code": 27
        },
        {
          "name": "no_session",
          "code": 28
        },
        {
          "name": "bad_signature",
          "code": 29
        },
        {
          "name": "small_mtu",
          "code": 30
        },
        {
          "name": "flash",
          "code": 31
        },
        {
          "name": "invalid",
          "code": 32
        },
        {
          "name": "out_of_range",
          "code": 33
        },
        {
          "name": "unknown_log",
          "code": 34
        },
        {
          "name": "no_diagnostics",
          "code": 35
        },
        {
          "name": "no_storage",
          "code": 36
        },
        {
          "name": "busy",
          "code": 37
        },
        {
          "name": "flights_only",
          "code": 38
        },
        {
          "name": "read_failed",
          "code": 40
        },
        {
          "name": "erased",
          "code": 41
        },
        {
          "name": "prompt_pending",
          "code": 42
        },
        {
          "name": "refused_on_device",
          "code": 43
        },
        {
          "name": "confirm_capture",
          "code": 44
        },
        {
          "name": "capture",
          "code": 45
        },
        {
          "name": "capturing",
          "code": 46
        },
        {
          "name": "not_capturing",
          "code": 47
        },
        {
          "name": "trusted",
          "code": 48
        },
        {
          "name": "untrusted",
          "code": 49
        },
        {
          "name": "forgotten",
          "code": 50
        },
        {
          "name": "unknown_browser",
          "code": 51
        },
        {
          "name": "not_own_transponder",
          "code": 52
        },
        {
          "name": "set_on_go",
          "code": 53
        },
        {
          "name": "confirm_pair",
          "code": 54
        },
        {
          "name": "pair",
          "code": 55
        },
        {
          "name": "paired",
          "code": 56
        },
        {
          "name": "not_found",
          "code": 57
        },
        {
          "name": "phones_connected",
          "code": 58
        },
        {
          "name": "narrow_link",
          "code": 59
        },
        {
          "name": "no_answer",
          "code": 60
        },
        {
          "name": "link_lost",
          "code": 61
        },
        {
          "name": "unknown_protocol",
          "code": 62
        },
        {
          "name": "window_closed",
          "code": 63
        },
        {
          "name": "not_own_flarm",
          "code": 64
        },
        {
          "name": "alarm",
          "code": 65
        },
        {
          "name": "aircraft_changed",
          "code": 66
        },
        {
          "name": "aircraft_full",
          "code": 67
        },
        {
          "name": "aircraft_taken",
          "code": 68
        }
      ]
    },
    "alarm": {
      "mirrors": {
        "type": "go::Alarm",
        "header": "products/skyblip_go/settings.h"
      },
      "values": [
        {
          "name": "off",
          "code": 0,
          "mirrors": "Off"
        },
        {
          "name": "visual",
          "code": 1,
          "mirrors": "Visual"
        },
        {
          "name": "soft",
          "code": 2,
          "mirrors": "Soft"
        },
        {
          "name": "loud",
          "code": 3,
          "mirrors": "Loud"
        }
      ]
    },
    "alarm_level": {
      "mirrors": {
        "type": "traffic::Level",
        "header": "core/traffic/alarm.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "advisory",
          "code": 1,
          "mirrors": "Advisory"
        }
      ]
    },
    "panel_drive": {
      "mirrors": {
        "type": "ports::PanelDrive",
        "header": "ports/display.h"
      },
      "values": [
        {
          "name": "standard",
          "code": 0,
          "mirrors": "Standard"
        },
        {
          "name": "held",
          "code": 1,
          "mirrors": "Held"
        }
      ]
    },
    "power_switch": {
      "mirrors": {
        "type": "power::Switch",
        "header": "core/power/cable.h"
      },
      "values": [
        {
          "name": "button",
          "code": 0,
          "mirrors": "Button"
        },
        {
          "name": "cable",
          "code": 1,
          "mirrors": "Cable"
        }
      ]
    },
    "firmware_channel": {
      "mirrors": {
        "type": "dfu::Channel",
        "header": "core/dfu/channel.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "release",
          "code": 1,
          "mirrors": "Release"
        },
        {
          "name": "beta",
          "code": 2,
          "mirrors": "Beta"
        },
        {
          "name": "development",
          "code": 3,
          "mirrors": "Development"
        }
      ]
    },
    "plot": {
      "mirrors": {
        "type": "go::RadarPlot",
        "header": "products/skyblip_go/settings.h"
      },
      "values": [
        {
          "name": "all",
          "code": 0,
          "mirrors": "All"
        },
        {
          "name": "to_scale",
          "code": 1,
          "mirrors": "ToScale"
        }
      ]
    },
    "units": {
      "mirrors": {
        "type": "go::Units",
        "header": "products/skyblip_go/settings.h"
      },
      "values": [
        {
          "name": "nautical",
          "code": 0,
          "mirrors": "Nautical"
        },
        {
          "name": "metric",
          "code": 1,
          "mirrors": "Metric"
        }
      ]
    },
    "flight": {
      "mirrors": {
        "type": "flight::FlightState",
        "header": "core/flight/state.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "ground",
          "code": 1,
          "mirrors": "Ground"
        },
        {
          "name": "airborne",
          "code": 2,
          "mirrors": "Airborne"
        }
      ]
    },
    "power_level": {
      "mirrors": {
        "type": "power::PowerLevel",
        "header": "core/power/cutoff.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "normal",
          "code": 1,
          "mirrors": "Normal"
        },
        {
          "name": "critical",
          "code": 2,
          "mirrors": "Critical"
        },
        {
          "name": "flat",
          "code": 3,
          "mirrors": "Flat"
        },
        {
          "name": "low",
          "code": 4,
          "mirrors": "Low"
        }
      ]
    },
    "group": {
      "mirrors": {
        "type": "comms::DiagnosticsReport::Group",
        "header": "core/comms/diagnostics.h"
      },
      "values": [
        {
          "name": "system",
          "code": 0,
          "mirrors": "System"
        },
        {
          "name": "radio",
          "code": 1,
          "mirrors": "Radio"
        },
        {
          "name": "traffic",
          "code": 2,
          "mirrors": "Traffic"
        },
        {
          "name": "gnss",
          "code": 3,
          "mirrors": "Gnss"
        },
        {
          "name": "power",
          "code": 4,
          "mirrors": "Power"
        },
        {
          "name": "adsb",
          "code": 5,
          "mirrors": "Adsb"
        },
        {
          "name": "capture",
          "code": 6,
          "mirrors": "Capture"
        }
      ]
    },
    "reset": {
      "mirrors": {
        "type": "power::ResetReason",
        "header": "core/power/reset_reason.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "power_on",
          "code": 1,
          "mirrors": "PowerOn"
        },
        {
          "name": "pin",
          "code": 2,
          "mirrors": "Pin"
        },
        {
          "name": "brownout",
          "code": 3,
          "mirrors": "Brownout"
        },
        {
          "name": "software",
          "code": 4,
          "mirrors": "Software"
        },
        {
          "name": "watchdog",
          "code": 5,
          "mirrors": "Watchdog"
        },
        {
          "name": "lockup",
          "code": 6,
          "mirrors": "Lockup"
        },
        {
          "name": "charger_wake",
          "code": 7,
          "mirrors": "ChargerWake"
        },
        {
          "name": "low_power_wake",
          "code": 8,
          "mirrors": "LowPowerWake"
        },
        {
          "name": "debug",
          "code": 9,
          "mirrors": "Debug"
        }
      ]
    },
    "gnss_config": {
      "mirrors": {
        "type": "ports::GnssConfigStage",
        "header": "ports/gnss.h"
      },
      "values": [
        {
          "name": "idle",
          "code": 0,
          "mirrors": "Idle"
        },
        {
          "name": "restarting",
          "code": 1,
          "mirrors": "Restarting"
        },
        {
          "name": "waking",
          "code": 2,
          "mirrors": "Waking"
        },
        {
          "name": "identifying",
          "code": 3,
          "mirrors": "Identifying"
        },
        {
          "name": "sending",
          "code": 4,
          "mirrors": "Sending"
        },
        {
          "name": "verifying",
          "code": 5,
          "mirrors": "Verifying"
        },
        {
          "name": "confirming",
          "code": 6,
          "mirrors": "Confirming"
        },
        {
          "name": "ready",
          "code": 7,
          "mirrors": "Ready"
        },
        {
          "name": "degraded",
          "code": 8,
          "mirrors": "Degraded"
        },
        {
          "name": "probing",
          "code": 9,
          "mirrors": "Probing"
        },
        {
          "name": "resetting",
          "code": 10,
          "mirrors": "Resetting"
        }
      ]
    },
    "gnss_band": {
      "mirrors": {
        "type": "ports::GnssBand",
        "header": "ports/gnss.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "l1",
          "code": 1,
          "mirrors": "L1"
        },
        {
          "name": "l1_l5",
          "code": 2,
          "mirrors": "L1L5"
        }
      ]
    },
    "reject": {
      "mirrors": {
        "type": "gnss::FixReject",
        "header": "core/gnss/validity.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "no_solution",
          "code": 1,
          "mirrors": "NoSolution"
        },
        {
          "name": "missing_rmc",
          "code": 2,
          "mirrors": "MissingRmc"
        },
        {
          "name": "missing_gga",
          "code": 3,
          "mirrors": "MissingGga"
        },
        {
          "name": "stale",
          "code": 4,
          "mirrors": "Stale"
        },
        {
          "name": "no_date",
          "code": 5,
          "mirrors": "NoDate"
        },
        {
          "name": "jump",
          "code": 6,
          "mirrors": "Jump"
        }
      ]
    },
    "charge": {
      "mirrors": {
        "type": "power::ChargeCondition",
        "header": "core/power/charging.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "ok",
          "code": 1,
          "mirrors": "Ok"
        },
        {
          "name": "too_cold",
          "code": 2,
          "mirrors": "TooCold"
        },
        {
          "name": "too_hot",
          "code": 3,
          "mirrors": "TooHot"
        }
      ]
    },
    "image": {
      "mirrors": {
        "type": "dfu::ImageState",
        "header": "core/dfu/update.h"
      },
      "values": [
        {
          "name": "confirmed",
          "code": 0,
          "mirrors": "Confirmed"
        },
        {
          "name": "probation",
          "code": 1,
          "mirrors": "Probation"
        },
        {
          "name": "reverted",
          "code": 2,
          "mirrors": "Reverted"
        },
        {
          "name": "refused",
          "code": 3,
          "mirrors": "Refused"
        }
      ]
    },
    "settings_fallback": {
      "mirrors": {
        "type": "settings::Fallback",
        "header": "core/settings/blob.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "prior",
          "code": 1,
          "mirrors": "Prior"
        },
        {
          "name": "defaults",
          "code": 2,
          "mirrors": "Defaults"
        }
      ]
    },
    "hub_image": {
      "mirrors": {
        "type": "dfu::HubImage",
        "header": "core/dfu/update.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "missing",
          "code": 1,
          "mirrors": "Missing"
        },
        {
          "name": "corrupt",
          "code": 2,
          "mirrors": "Corrupt"
        },
        {
          "name": "unreadable",
          "code": 3,
          "mirrors": "Unreadable"
        },
        {
          "name": "writing",
          "code": 4,
          "mirrors": "Writing"
        },
        {
          "name": "held",
          "code": 5,
          "mirrors": "Held"
        }
      ]
    },
    "export_reference": {
      "mirrors": {
        "type": "comms::ExportReference",
        "header": "core/comms/peer.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "go",
          "code": 1,
          "mirrors": "Go"
        },
        {
          "name": "own",
          "code": 2,
          "mirrors": "Own"
        }
      ]
    },
    "bravo": {
      "mirrors": {
        "type": "comms::BravoState",
        "header": "core/comms/peer.h",
        "off_the_wire": [
          "Unpaired"
        ]
      },
      "values": [
        {
          "name": "waiting",
          "code": 1,
          "mirrors": "Waiting"
        },
        {
          "name": "live",
          "code": 2,
          "mirrors": "Live"
        },
        {
          "name": "link_down",
          "code": 3,
          "mirrors": "LinkDown"
        },
        {
          "name": "receiver_down",
          "code": 4,
          "mirrors": "ReceiverDown"
        },
        {
          "name": "no_utc",
          "code": 5,
          "mirrors": "NoUtc"
        },
        {
          "name": "gps_off",
          "code": 6,
          "mirrors": "GpsOff"
        },
        {
          "name": "waiting_gps_off",
          "code": 7,
          "mirrors": "WaitingGpsOff"
        },
        {
          "name": "waiting_utc",
          "code": 8,
          "mirrors": "WaitingUtc"
        },
        {
          "name": "finds_fix",
          "code": 9,
          "mirrors": "FindsFix"
        },
        {
          "name": "cell_low",
          "code": 10,
          "mirrors": "CellLow"
        },
        {
          "name": "untimed",
          "code": 11,
          "mirrors": "Untimed"
        }
      ]
    },
    "utc_source": {
      "mirrors": {
        "type": "comms::UtcSource",
        "header": "core/comms/peer.h"
      },
      "values": [
        {
          "name": "own",
          "code": 0,
          "mirrors": "Own"
        },
        {
          "name": "go",
          "code": 1,
          "mirrors": "Go"
        }
      ]
    },
    "gnss_stage": {
      "mirrors": {
        "type": "gnss::Stage",
        "header": "core/gnss/acquisition.h"
      },
      "values": [
        {
          "name": "silent",
          "code": 0,
          "mirrors": "Silent"
        },
        {
          "name": "blind",
          "code": 1,
          "mirrors": "Blind"
        },
        {
          "name": "solving",
          "code": 2,
          "mirrors": "Solving"
        },
        {
          "name": "fixed",
          "code": 3,
          "mirrors": "Fixed"
        }
      ]
    },
    "climb_source": {
      "mirrors": {
        "type": "model::ClimbSource",
        "header": "core/model/aircraft.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "gnss",
          "code": 1,
          "mirrors": "Gnss"
        },
        {
          "name": "barometric",
          "code": 2,
          "mirrors": "Barometric"
        }
      ]
    },
    "product": {
      "mirrors": {
        "type": "dfu::Product",
        "header": "core/dfu/update.h"
      },
      "values": [
        {
          "name": "go",
          "code": 0,
          "mirrors": "Go"
        },
        {
          "name": "bravo",
          "code": 1,
          "mirrors": "Bravo"
        },
        {
          "name": "skypost",
          "code": 2,
          "mirrors": "Skypost"
        }
      ]
    },
    "variant": {
      "mirrors": {
        "type": "identity::Variant",
        "header": "core/identity/variant.h"
      },
      "values": [
        {
          "name": "standard",
          "code": 0,
          "mirrors": "Standard"
        },
        {
          "name": "plus",
          "code": 1,
          "mirrors": "Plus"
        },
        {
          "name": "deck",
          "code": 2,
          "mirrors": "Deck"
        }
      ]
    },
    "log": {
      "mirrors": {
        "type": "store::SectorOwner",
        "header": "core/store/sector.h",
        "off_the_wire": [
          "None"
        ]
      },
      "values": [
        {
          "name": "flights",
          "code": 1,
          "mirrors": "Flights"
        },
        {
          "name": "diagnostics",
          "code": 2,
          "mirrors": "Diagnostics"
        }
      ]
    },
    "capture_profile": {
      "mirrors": {
        "type": "comms::CaptureProfile",
        "header": "core/comms/diagnostics.h"
      },
      "values": [
        {
          "name": "full",
          "code": 0,
          "mirrors": "Full"
        },
        {
          "name": "power_run",
          "code": 1,
          "mirrors": "PowerRun"
        },
        {
          "name": "flight_run",
          "code": 2,
          "mirrors": "FlightRun"
        },
        {
          "name": "stop",
          "code": 3,
          "mirrors": "Stop"
        },
        {
          "name": "mode_s",
          "code": 4,
          "mirrors": "ModeS"
        },
        {
          "name": "screen",
          "code": 5,
          "mirrors": "Screen"
        }
      ]
    },
    "staged_check": {
      "mirrors": {
        "type": "ports::StagedCheck",
        "header": "ports/dfu.h"
      },
      "values": [
        {
          "name": "unchecked",
          "code": 0,
          "mirrors": "Unchecked"
        },
        {
          "name": "matched",
          "code": 1,
          "mirrors": "Matched"
        },
        {
          "name": "damaged",
          "code": 2,
          "mirrors": "Damaged"
        },
        {
          "name": "unreadable",
          "code": 3,
          "mirrors": "Unreadable"
        },
        {
          "name": "undigested",
          "code": 4,
          "mirrors": "Undigested"
        }
      ]
    },
    "swap_type": {
      "mirrors": {
        "type": "ports::SwapType",
        "header": "ports/dfu.h"
      },
      "values": [
        {
          "name": "unknown",
          "code": 0,
          "mirrors": "Unknown"
        },
        {
          "name": "none",
          "code": 1,
          "mirrors": "None"
        },
        {
          "name": "test",
          "code": 2,
          "mirrors": "Test"
        },
        {
          "name": "permanent",
          "code": 3,
          "mirrors": "Permanent"
        },
        {
          "name": "revert",
          "code": 4,
          "mirrors": "Revert"
        },
        {
          "name": "fail",
          "code": 5,
          "mirrors": "Fail"
        },
        {
          "name": "panic",
          "code": 6,
          "mirrors": "Panic"
        }
      ]
    },
    "proof": {
      "mirrors": {
        "type": "dfu::Proof",
        "header": "core/dfu/update.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "booted",
          "code": 1,
          "mirrors": "Booted"
        },
        {
          "name": "started",
          "code": 2,
          "mirrors": "Started"
        },
        {
          "name": "gnss_heard",
          "code": 3,
          "mirrors": "GnssHeard"
        },
        {
          "name": "hub_bootable",
          "code": 4,
          "mirrors": "HubBootable"
        },
        {
          "name": "proven",
          "code": 5,
          "mirrors": "Proven"
        },
        {
          "name": "confirm_failed",
          "code": 6,
          "mirrors": "ConfirmFailed"
        }
      ]
    },
    "no_tx": {
      "mirrors": {
        "type": "timing::NoTx",
        "header": "core/timing/transmit_gate.h",
        "off_the_wire": [
          "None"
        ]
      },
      "values": [
        {
          "name": "address",
          "code": 1,
          "mirrors": "Address"
        },
        {
          "name": "radio",
          "code": 2,
          "mirrors": "Radio"
        },
        {
          "name": "gnss",
          "code": 3,
          "mirrors": "Gnss"
        },
        {
          "name": "fix",
          "code": 4,
          "mirrors": "Fix"
        },
        {
          "name": "utc",
          "code": 5,
          "mirrors": "Utc"
        },
        {
          "name": "pps",
          "code": 6,
          "mirrors": "Pps"
        },
        {
          "name": "held",
          "code": 7,
          "mirrors": "Held"
        }
      ]
    },
    "screen_test": {
      "mirrors": {
        "type": "comms::ScreenTestStep",
        "header": "core/comms/screen_test.h",
        "off_the_wire": [
          "None"
        ]
      },
      "values": [
        {
          "name": "electrical",
          "code": 1,
          "mirrors": "Electrical"
        },
        {
          "name": "stock",
          "code": 2,
          "mirrors": "Stock"
        },
        {
          "name": "held",
          "code": 3,
          "mirrors": "Held"
        },
        {
          "name": "split",
          "code": 4,
          "mirrors": "Split"
        },
        {
          "name": "vcom",
          "code": 5,
          "mirrors": "Vcom"
        },
        {
          "name": "lilygo",
          "code": 6,
          "mirrors": "Lilygo"
        },
        {
          "name": "reink",
          "code": 7,
          "mirrors": "Reink"
        },
        {
          "name": "reink5",
          "code": 8,
          "mirrors": "Reink5"
        },
        {
          "name": "lilygo_fast",
          "code": 9,
          "mirrors": "LilygoFast"
        },
        {
          "name": "rested",
          "code": 10,
          "mirrors": "Rested"
        }
      ]
    },
    "relay_mode": {
      "mirrors": {
        "type": "uplink::RelayMode",
        "header": "core/uplink/relay_table.h"
      },
      "values": [
        {
          "name": "normal",
          "code": 0,
          "mirrors": "Normal"
        },
        {
          "name": "wide",
          "code": 1,
          "mirrors": "Wide"
        }
      ]
    },
    "feed_source": {
      "mirrors": {
        "type": "skypost::FeedSource",
        "header": "products/skypost/settings.h"
      },
      "values": [
        {
          "name": "ogn",
          "code": 0,
          "mirrors": "Ogn"
        },
        {
          "name": "adsbfi",
          "code": 1,
          "mirrors": "AdsbFi"
        },
        {
          "name": "both",
          "code": 2,
          "mirrors": "Both"
        }
      ]
    },
    "capability": {
      "values": [
        {
          "name": "station_status",
          "code": 0
        },
        {
          "name": "diagnostics",
          "code": 1
        },
        {
          "name": "protocols",
          "code": 2
        },
        {
          "name": "browsers",
          "code": 3
        },
        {
          "name": "capture",
          "code": 4
        },
        {
          "name": "pairing",
          "code": 5
        },
        {
          "name": "aircraft_list",
          "code": 6
        },
        {
          "name": "flight_log",
          "code": 7
        },
        {
          "name": "nmea",
          "code": 8
        },
        {
          "name": "recovery",
          "code": 9
        },
        {
          "name": "power_off",
          "code": 10
        },
        {
          "name": "gnss_cold_start",
          "code": 11
        },
        {
          "name": "wifi_update",
          "code": 12
        }
      ]
    },
    "station_relay": {
      "mirrors": {
        "type": "skypost::RelayStatusReason",
        "header": "products/skypost/state.h"
      },
      "values": [
        {
          "name": "battery_flat",
          "code": 0,
          "mirrors": "OffBatteryFlat"
        },
        {
          "name": "no_pps",
          "code": 1,
          "mirrors": "TxOffNoPps"
        },
        {
          "name": "not_activated",
          "code": 2,
          "mirrors": "TxOffNotActivated"
        },
        {
          "name": "airtime",
          "code": 3,
          "mirrors": "TxOffAirtime"
        },
        {
          "name": "no_wifi",
          "code": 4,
          "mirrors": "NoFeedNoWifi"
        },
        {
          "name": "no_feed",
          "code": 5,
          "mirrors": "NoFeedSource"
        },
        {
          "name": "list_old",
          "code": 6,
          "mirrors": "TxOffListOld"
        },
        {
          "name": "no_aircraft",
          "code": 7,
          "mirrors": "IdleNoAircraft"
        },
        {
          "name": "relaying",
          "code": 8,
          "mirrors": "Relaying"
        }
      ]
    },
    "wifi_status": {
      "mirrors": {
        "type": "ports::WifiStatus",
        "header": "ports/station_network.h"
      },
      "values": [
        {
          "name": "disconnected",
          "code": 0,
          "mirrors": "Disconnected"
        },
        {
          "name": "connecting",
          "code": 1,
          "mirrors": "Connecting"
        },
        {
          "name": "connected",
          "code": 2,
          "mirrors": "Connected"
        }
      ]
    },
    "wifi_join_error": {
      "values": [
        {
          "name": "none",
          "code": 0
        },
        {
          "name": "failed",
          "code": 1
        },
        {
          "name": "wrong_password",
          "code": 2
        },
        {
          "name": "timed_out",
          "code": 3
        },
        {
          "name": "not_found",
          "code": 4
        },
        {
          "name": "no_address",
          "code": 5
        }
      ]
    },
    "feed_error": {
      "mirrors": {
        "type": "ports::FeedError",
        "header": "ports/station_network.h"
      },
      "values": [
        {
          "name": "none",
          "code": 0,
          "mirrors": "None"
        },
        {
          "name": "no_network",
          "code": 1,
          "mirrors": "NoNetwork"
        },
        {
          "name": "name_not_resolved",
          "code": 2,
          "mirrors": "NameNotResolved"
        },
        {
          "name": "connection_refused",
          "code": 3,
          "mirrors": "ConnectionRefused"
        },
        {
          "name": "timed_out",
          "code": 4,
          "mirrors": "TimedOut"
        },
        {
          "name": "closed_by_server",
          "code": 5,
          "mirrors": "ClosedByServer"
        },
        {
          "name": "request_rejected",
          "code": 6,
          "mirrors": "RequestRejected"
        },
        {
          "name": "line_too_long",
          "code": 7,
          "mirrors": "LineTooLong"
        }
      ]
    },
    "station_update": {
      "mirrors": {
        "type": "skypost::UpdateStage",
        "header": "products/skypost/state.h"
      },
      "values": [
        {
          "name": "on_trial",
          "code": 0,
          "mirrors": "OnTrial"
        },
        {
          "name": "up_to_date",
          "code": 1,
          "mirrors": "UpToDate"
        },
        {
          "name": "waiting",
          "code": 2,
          "mirrors": "Waiting"
        },
        {
          "name": "downloading",
          "code": 3,
          "mirrors": "Downloading"
        },
        {
          "name": "verifying",
          "code": 4,
          "mirrors": "Verifying"
        },
        {
          "name": "rebooting",
          "code": 5,
          "mirrors": "Rebooting"
        },
        {
          "name": "refused_older",
          "code": 6,
          "mirrors": "RefusedOlder"
        },
        {
          "name": "failed",
          "code": 7,
          "mirrors": "Failed"
        },
        {
          "name": "rolling_back",
          "code": 8,
          "mirrors": "RollingBack"
        }
      ]
    },
    "command": {
      "values": [
        {
          "name": "acknowledgement",
          "code": 0
        },
        {
          "name": "get",
          "code": 1
        },
        {
          "name": "config",
          "code": 2
        },
        {
          "name": "defaults",
          "code": 3
        },
        {
          "name": "set",
          "code": 4
        },
        {
          "name": "status",
          "code": 5
        },
        {
          "name": "timing",
          "code": 6
        },
        {
          "name": "flash",
          "code": 7
        },
        {
          "name": "radio",
          "code": 8
        },
        {
          "name": "diagnostics",
          "code": 9
        },
        {
          "name": "update",
          "code": 10
        },
        {
          "name": "dfu",
          "code": 11
        },
        {
          "name": "recovery",
          "code": 12
        },
        {
          "name": "power_off",
          "code": 13
        },
        {
          "name": "challenge",
          "code": 14
        },
        {
          "name": "register",
          "code": 15
        },
        {
          "name": "registration",
          "code": 16
        },
        {
          "name": "unlock",
          "code": 17
        },
        {
          "name": "list",
          "code": 18
        },
        {
          "name": "read",
          "code": 19
        },
        {
          "name": "erase",
          "code": 20
        },
        {
          "name": "log",
          "code": 21
        },
        {
          "name": "session",
          "code": 22
        },
        {
          "name": "chunk",
          "code": 23
        },
        {
          "name": "gnss_cold_start",
          "code": 24
        },
        {
          "name": "ownship",
          "code": 25
        },
        {
          "name": "observation",
          "code": 26
        },
        {
          "name": "health",
          "code": 27
        },
        {
          "name": "peer_claim",
          "code": 28
        },
        {
          "name": "capture",
          "code": 29
        },
        {
          "name": "browser_challenge",
          "code": 30
        },
        {
          "name": "trust_browser",
          "code": 31
        },
        {
          "name": "browsers",
          "code": 32
        },
        {
          "name": "browser",
          "code": 33
        },
        {
          "name": "forget_browser",
          "code": 34
        },
        {
          "name": "install_report",
          "code": 35
        },
        {
          "name": "protocols",
          "code": 36
        },
        {
          "name": "attest",
          "code": 37
        },
        {
          "name": "attestation",
          "code": 38
        },
        {
          "name": "identity",
          "code": 39
        },
        {
          "name": "pair",
          "code": 40
        },
        {
          "name": "aircraft_list",
          "code": 41
        },
        {
          "name": "aircraft",
          "code": 42
        },
        {
          "name": "station_status",
          "code": 43
        }
      ]
    }
  }
});
