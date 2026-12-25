set_config_string(${DEFAULT_IMAGE} CONFIG_MCUBOOT_EXTRA_IMGTOOL_ARGS
  "--custom-tlv 0xa2 0x01")

sysbuild_cache_set(VAR mcuboot_EXTRA_CONF_FILE APPEND REMOVE_DUPLICATES
  ${CMAKE_CURRENT_LIST_DIR}/../common/sysbuild/mcuboot.conf)
