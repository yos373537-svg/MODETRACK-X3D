cmake_minimum_required(VERSION 3.22)
project(ModeTrackX3D VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(ModeTrackX3D
    COMPANY_NAME "ModeTrack"
    PLUGIN_MANUFACTURER_CODE Mdtk
    PLUGIN_CODE Mx3d
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "ModeTrack X3D")
target_sources(ModeTrackX3D PRIVATE Plugin.cpp)
target_compile_definitions(ModeTrackX3D PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ModeTrackX3D PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
