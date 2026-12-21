##
# @file CMakeLists.txt
# @brief libble_midi - reusable BLE MIDI codec/profile/parser (no tkl/piano deps)
#/

if (CONFIG_ENABLE_PIANO_LUX_BLE_MIDI STREQUAL "y")

set(LIBBLE_MIDI_PATH ${CMAKE_CURRENT_LIST_DIR})

target_sources(${EXAMPLE_LIB}
    PRIVATE
        ${LIBBLE_MIDI_PATH}/src/ble_midi_uuid.c
        ${LIBBLE_MIDI_PATH}/src/ble_midi_codec.c
        ${LIBBLE_MIDI_PATH}/src/ble_midi_message.c
        ${LIBBLE_MIDI_PATH}/src/ble_midi_profile.c
        ${LIBBLE_MIDI_PATH}/src/ble_midi_parser.c
)

target_include_directories(${EXAMPLE_LIB}
    PRIVATE
        ${LIBBLE_MIDI_PATH}/include
)

endif()
