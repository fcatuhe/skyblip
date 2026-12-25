cmake_minimum_required(VERSION 3.20.0)

set(SKYBLIP_PRODUCT_NAME skypost)
include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/skyblip.cmake)

skyblip_product_board(t_beam_supreme/esp32s3/procpu)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(skypost LANGUAGES C CXX)

skyblip_shared_layers()

file(GLOB SKYPOST_SOURCES
  ${CMAKE_CURRENT_LIST_DIR}/*.cpp
  ${CMAKE_CURRENT_LIST_DIR}/pages/*.cpp
  ${CMAKE_CURRENT_LIST_DIR}/services/*.cpp
)
target_sources(app PRIVATE ${SKYPOST_SOURCES})
