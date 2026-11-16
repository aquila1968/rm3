§cmake_minimum_required(VERSION 3.20.0)
list(APPEND BOARD_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../platform-seeedboards/zephyr/nrf")
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(test1)

target_sources(app PRIVATE src/main.c)
