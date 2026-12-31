# Checks for the Neural Amp Modeler engine (Source/dsp/NamModel.cpp), without JUCE.
#
#     cmake -S tests/nam_check -B build-nam -G "Visual Studio 17 2022" -A x64 -DFETCHCONTENT_SOURCE_DIR_NAMCORE=<an existing clone, or leave out to fetch>
#     cmake --build build-nam --config Release
#     build-nam/Release/nam_check.exe
#
# The models it runs are the test models in NeuralAmpModelerCore's own example_models folder (MIT licence, made by that project for its tests).
# They are used from the fetched copy and are not part of this repository.
cmake_minimum_required (VERSION 3.22)
project (NamCheck LANGUAGES C CXX)
include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/Nam.cmake)
add_executable (nam_check main.cpp)
target_link_libraries (nam_check PRIVATE ShredNam)
target_compile_definitions (nam_check PRIVATE NAM_EXAMPLES="${SHRED_NAM_CORE_DIR}/example_models")

# nam_levels: how loud each profile is for a guitar-like signal (used to check level matching)
add_executable (nam_levels levels.cpp)
target_link_libraries (nam_levels PRIVATE ShredNam)
target_compile_features (nam_levels PRIVATE cxx_std_17)
