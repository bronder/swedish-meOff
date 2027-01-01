# The Reverb pedal's Spring type: the library `ShredSpring` = Source/dsp/fx/SpringReverb.cpp + the spring DSP of AELAPSE (GPL-3.0, in vendor/aelapse-spring).
# C++20 for the vendored code (the app stays C++17: SpringReverb.h shows none of it). Included by Nam.cmake, so every target that links ShredNam gets it.
if (NOT TARGET ShredSpring)
    add_library (ShredSpring STATIC
        ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp/fx/SpringReverb.cpp
        ${CMAKE_CURRENT_LIST_DIR}/../vendor/aelapse-spring/processors/springs/Springs.cpp)
    target_compile_features (ShredSpring PRIVATE cxx_std_20)
    set_target_properties (ShredSpring PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories (ShredSpring PUBLIC ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp)
    target_include_directories (ShredSpring PRIVATE
        ${CMAKE_CURRENT_LIST_DIR}/../vendor/aelapse-spring/include
        ${CMAKE_CURRENT_LIST_DIR}/../vendor/aelapse-spring/gcem/include)
endif ()
