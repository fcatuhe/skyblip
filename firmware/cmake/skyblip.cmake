set(SKYBLIP_FIRMWARE ${CMAKE_CURRENT_LIST_DIR}/..)

set(CONF_FILE ${SKYBLIP_FIRMWARE}/products/common/prj.conf ${CMAKE_CURRENT_SOURCE_DIR}/prj.conf)

function(skyblip_shared_layers)
  target_include_directories(app PRIVATE ${SKYBLIP_FIRMWARE} ${SKYBLIP_FIRMWARE}/vendor)

  file(GLOB_RECURSE shared
    ${SKYBLIP_FIRMWARE}/protocols/*.cpp
    ${SKYBLIP_FIRMWARE}/core/*.cpp
    ${SKYBLIP_FIRMWARE}/disciplines/*.cpp
    ${SKYBLIP_FIRMWARE}/ui/*.cpp
    ${SKYBLIP_FIRMWARE}/runtime/*.cpp
    ${SKYBLIP_FIRMWARE}/products/common/*.cpp
    ${SKYBLIP_FIRMWARE}/hardware/parts/*.cpp
    ${SKYBLIP_FIRMWARE}/hardware/platform/zephyr/*.cpp
  )
  list(FILTER shared EXCLUDE REGEX "/test_[^/]*\\.cpp$")
  list(FILTER shared EXCLUDE REGEX "/protocols/[^/]+/test/")
  if(NOT CONFIG_SKYBLIP_ACTIVATION)
    list(REMOVE_ITEM shared ${SKYBLIP_FIRMWARE}/hardware/platform/zephyr/identity.cpp)
  endif()
  if(NOT CONFIG_SKYBLIP_IMU_IMAGE)
    list(REMOVE_ITEM shared ${SKYBLIP_FIRMWARE}/hardware/platform/zephyr/imu_firmware.cpp)
  endif()
  if(NOT CONFIG_BT_CENTRAL)
    list(REMOVE_ITEM shared ${SKYBLIP_FIRMWARE}/hardware/platform/zephyr/central.cpp)
  endif()
  if(NOT CONFIG_USB_DEVICE_STACK_NEXT)
    list(REMOVE_ITEM shared ${SKYBLIP_FIRMWARE}/hardware/platform/zephyr/usb_link.cpp)
  endif()
  if(NOT CONFIG_WIFI)
    list(REMOVE_ITEM shared ${SKYBLIP_FIRMWARE}/hardware/platform/zephyr/station_network.cpp)
  endif()
  target_sources(app PRIVATE ${shared})

  file(GLOB monocypher ${SKYBLIP_FIRMWARE}/vendor/monocypher/*.c)
  target_sources(app PRIVATE ${monocypher})

  if(CONFIG_MCUMGR_GRP_IMG)
    target_link_libraries(app PRIVATE MCUBOOT_BOOTUTIL)
  endif()
  if(CONFIG_SKYBLIP_IMU_IMAGE)
    skyblip_imu_image()
  endif()
  if(CONFIG_SKYBLIP_ACTIVATION)
    skyblip_server_key()
  endif()
  if(CONFIG_WIFI)
    generate_inc_file_for_target(app ${SKYBLIP_FIRMWARE}/keys/tls_roots.pem
      ${ZEPHYR_BINARY_DIR}/include/generated/tls_roots.pem.inc)
  endif()
endfunction()

function(skyblip_server_key)
  set(key ${SKYBLIP_FIRMWARE}/keys/server.pub)
  if(NOT EXISTS ${key})
    message(FATAL_ERROR "no server public key at ${key}: every activated product trusts it, and no unit could be activated without it")
  endif()
  file(READ ${key} hex)
  string(STRIP "${hex}" hex)
  if(NOT hex MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "${key} is not lowercase hex")
  endif()
  string(LENGTH "${hex}" digits)
  if(NOT digits EQUAL 64)
    message(FATAL_ERROR "${key} holds ${digits} hex digits, not the 64 of an Ed25519 public key")
  endif()
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " key_bytes ${hex})
  file(GENERATE OUTPUT ${ZEPHYR_BINARY_DIR}/include/generated/skyblip_server_key.inc
       CONTENT "${key_bytes}\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${key})
  message(STATUS "skyBlip trusts the server key in ${key}")
endfunction()

function(skyblip_imu_image)
  set(image ${SKYBLIP_FIRMWARE}/hardware/parts/bhi260/firmware/BHI260AP.fw)
  set(generated ${ZEPHYR_BINARY_DIR}/include/generated)
  if(CONFIG_SKYBLIP_IMU_IMAGE_LINKED)
    generate_inc_file_for_target(app ${image} ${generated}/bhi260ap_fw.inc)
  endif()
  file(SHA256 ${image} digest)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " digest_bytes ${digest})
  file(GENERATE OUTPUT ${generated}/bhi260ap_fw_sha256.inc CONTENT "${digest_bytes}\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${image})
endfunction()

function(skyblip_product_board board)
  string(REGEX REPLACE "/.*$" "" declared "${board}")
  string(REGEX REPLACE "/.*$" "" requested "${BOARD}")
  if(DEFINED BOARD AND NOT "${requested}" STREQUAL "${declared}")
    message(FATAL_ERROR
      "${PROJECT_NAME}${SKYBLIP_PRODUCT_NAME} is a ${board} product: refusing to build it for ${BOARD}")
  endif()
  if(NOT DEFINED BOARD)
    set(BOARD ${board} CACHE STRING "board this product ships on" FORCE)
  endif()
  unset(CONF_FILE CACHE)
  if(NOT "${board}" MATCHES "/esp32")
    set(CONF_FILE ${SKYBLIP_FIRMWARE}/products/common/prj.conf
      ${SKYBLIP_FIRMWARE}/products/common/nrf52.conf ${CMAKE_CURRENT_SOURCE_DIR}/prj.conf PARENT_SCOPE)
  endif()
endfunction()
