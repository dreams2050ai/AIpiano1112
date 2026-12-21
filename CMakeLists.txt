##
# @file CMakeLists.txt
# @brief AIpiano1112 pixel-piano BLE MIDI
#/

set(APP_PATH ${CMAKE_CURRENT_LIST_DIR})
get_filename_component(APP_NAME ${APP_PATH} NAME)

file(GLOB APP_SRCS CONFIGURE_DEPENDS ${APP_PATH}/src/*.c)
set(APP_INC ${APP_PATH}/include)

add_library(${EXAMPLE_LIB})

target_sources(${EXAMPLE_LIB}
    PRIVATE
        ${APP_SRCS}
    )

target_include_directories(${EXAMPLE_LIB}
    PRIVATE
        ${APP_INC}
    )

if (CONFIG_ENABLE_PIANO_LUX_BLE_MIDI STREQUAL "y")
    add_subdirectory(${APP_PATH}/components/libble_midi)
endif()
