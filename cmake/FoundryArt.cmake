# The Foundry interface's art, icons and fonts, embedded in the program as BinaryData (names like knob_body_png).
# Call amp_use_foundry_art (<target>) after juce_add_plugin / juce_add_console_app.
function (amp_use_foundry_art target)
    if (NOT TARGET AmpSimArt)
        set (ui_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Source/UI")
        file (GLOB art_png CONFIGURE_DEPENDS "${ui_dir}/art_mix/*.png")
        file (GLOB art_svg CONFIGURE_DEPENDS "${ui_dir}/art_mix/icons/*.svg")
        file (GLOB art_fonts CONFIGURE_DEPENDS "${ui_dir}/fonts/*.ttf")
        # The recorder's instrument sounds (FLAC and the list of them) travel in the same BinaryData: see Source/RecorderSounds.h.
        file (GLOB art_sounds CONFIGURE_DEPENDS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Source/sounds/*.flac" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../Source/sounds/sounds.json")
        juce_add_binary_data (AmpSimArt SOURCES ${art_png} ${art_svg} ${art_fonts} ${art_sounds})
        target_link_libraries (AmpSimArt PRIVATE juce::juce_recommended_config_flags)
        set_target_properties (AmpSimArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    endif ()

    target_link_libraries (${target} PRIVATE AmpSimArt)
endfunction ()
