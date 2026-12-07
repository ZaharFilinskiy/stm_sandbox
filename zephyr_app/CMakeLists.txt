cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(radio_latency)
target_sources(app PRIVATE main.c)
target_include_directories(app PRIVATE ../Core/Inc)
get_filename_component(board_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(board_archive "${board_root}/build/board/libboard.a")
find_program(GNU_MAKE NAMES gmake make REQUIRED)
add_custom_target(board_services
    COMMAND "${GNU_MAKE}" -C "${board_root}" BUILD=build/board build/board/libboard.a
    BYPRODUCTS "${board_archive}"
    VERBATIM)
add_dependencies(app board_services)
target_link_libraries(app PUBLIC "${board_archive}")
zephyr_ld_options(-Wl,--defsym=__settings_a_start__=0x081c0000 -Wl,--defsym=__settings_b_start__=0x081e0000)
