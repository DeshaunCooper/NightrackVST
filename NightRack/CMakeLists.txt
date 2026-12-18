cmake_minimum_required(VERSION 3.22)
project(NightRack VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

option(RACK_COPY_PLUGIN "Install locally after building" OFF)
set(RACK_JUCE_DIR "" CACHE PATH "Optional path to a JUCE 8 checkout")
if(RACK_JUCE_DIR)
    add_subdirectory("${RACK_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.4
        URL_HASH SHA256=0effe9823a6fd8a4f98e5c08be7d308350e417b2d15dcf34011e778fefbbf005)
    FetchContent_MakeAvailable(JUCE)
endif()

option(RACK_BUILD_AAX "Build an unsigned AAX Native bundle on macOS or Windows x64" OFF)
set(RACK_AAX_SDK "" CACHE PATH "Optional external AAX SDK root; otherwise use JUCE bundled SDK")
set(rack_formats VST3 Standalone)
if(RACK_BUILD_AAX)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Darwin" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Windows")
        message(FATAL_ERROR "NightRack AAX requires macOS or Windows x64.")
    endif()
    if(RACK_COPY_PLUGIN)
        message(FATAL_ERROR "Disable RACK_COPY_PLUGIN for unsigned AAX builds.")
    endif()
    if(RACK_AAX_SDK)
        juce_set_aax_sdk_path("${RACK_AAX_SDK}")
    endif()
    list(APPEND rack_formats AAX)
endif()
if(APPLE)
    list(APPEND rack_formats AU)
endif()

juce_add_plugin(NightRack
    PRODUCT_NAME "NightRack"
    COMPANY_NAME "Tonal Boy Audio"
    BUNDLE_ID "com.tonalboyaudio.nightrack"
    PLUGIN_MANUFACTURER_CODE TbAu
    PLUGIN_CODE Nrk1
    FORMATS ${rack_formats}
    VST3_CATEGORIES Fx Dynamics
    AAX_IDENTIFIER com.tonalboyaudio.nightrack.aax
    AAX_CATEGORY AAX_ePlugInCategory_Harmonic
    AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE
    IS_MIDI_EFFECT FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Use the audio input to monitor vocals through NightRack."
    COPY_PLUGIN_AFTER_BUILD ${RACK_COPY_PLUGIN})

target_sources(NightRack PRIVATE Rack.cpp)
target_compile_definitions(NightRack PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(NightRack PRIVATE juce::juce_audio_utils juce::juce_dsp)
enable_testing()
add_executable(RackTest Test.cpp)
target_include_directories(RackTest PRIVATE "$<TARGET_PROPERTY:NightRack,INCLUDE_DIRECTORIES>")
target_compile_definitions(RackTest PRIVATE "$<TARGET_PROPERTY:NightRack,COMPILE_DEFINITIONS>")
target_link_libraries(RackTest PRIVATE NightRack)
add_test(NAME RackTest COMMAND RackTest)
