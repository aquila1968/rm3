cmake_minimum_required(VERSION 3.20.0)
list(APPEND BOARD_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../platform-seeedboards/zephyr/nrf")
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(rm3)

target_sources(app PRIVATE src/main.c)

# Build the pinned ST register driver alongside the application.
target_sources(app PRIVATE drivers/lsm6dsk320x/lsm6dsk320x_reg.c)
target_include_directories(app PRIVATE drivers/lsm6dsk320x)
