cmake_minimum_required(VERSION 3.20.0)

project(shared_layers LANGUAGES NONE)
add_library(app OBJECT)
set(ZEPHYR_BINARY_DIR ${CMAKE_BINARY_DIR}/zephyr)

function(generate_inc_file_for_target target source generated)
  file(SIZE ${source} bytes)
  file(WRITE ${generated} "${bytes}\n")
endfunction()

include(${CMAKE_CURRENT_LIST_DIR}/../../../cmake/skyblip.cmake)
skyblip_shared_layers()

get_target_property(sources app SOURCES)
string(REPLACE ";" "\n" sources "${sources}")
file(WRITE ${CMAKE_BINARY_DIR}/app_sources.txt "${sources}\n")
