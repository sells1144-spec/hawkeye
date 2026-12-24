cmake_minimum_required(VERSION 3.22)
project(HawkEye VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(HawkEye PRODUCT_NAME "HawkEye" FORMATS VST3 NEEDS_WEBVIEW2 TRUE
  PLUGIN_MANUFACTURER_CODE Hwke PLUGIN_CODE Hka1 VST3_CATEGORIES Fx Analyzer)
juce_add_binary_data(ui SOURCES ui.html)
target_sources(HawkEye PRIVATE Plugin.cpp)
target_compile_definitions(HawkEye PUBLIC JUCE_WEB_BROWSER=1
  JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(HawkEye PRIVATE ui juce::juce_audio_utils juce::juce_gui_extra)
