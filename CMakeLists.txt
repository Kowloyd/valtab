cmake_minimum_required (VERSION 3.22)
project (EWS4 VERSION 1.0.0 LANGUAGES C CXX)
set (CMAKE_CXX_STANDARD 20)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set (CMAKE_BUILD_TYPE Release)
endif()
if (APPLE)
    set (CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
    set (CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")          # universal binary: Apple Silicon + Intel
    enable_language (OBJC OBJCXX)
endif()

option (EWS_TESTS "Build the console test program" ON)
option (EWS_COPY "Install the plugin into the user's plugin folders after building" ON)
option (EWS_PLUGIN "Build the plugin targets" ON)

# JUCE: use a local checkout when given (-DEWS_JUCE_PATH=/path/to/JUCE), otherwise download the tested version.
set (EWS_JUCE_PATH "" CACHE PATH "Path to a JUCE checkout")
if (EWS_JUCE_PATH)
    add_subdirectory ("${EWS_JUCE_PATH}" JUCE EXCLUDE_FROM_ALL)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable (JUCE)
endif()

file (GLOB_RECURSE EWS_SOURCES CONFIGURE_DEPENDS Source/*.cpp Source/*.h)
file (GLOB EWS_RES CONFIGURE_DEPENDS Resources/Photos/*.jpg Resources/Fonts/*.otf Resources/Fonts/*.ttf)
juce_add_binary_data (EwsData SOURCES ${EWS_RES})
set_target_properties (EwsData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set (EWS_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 ${EWS_EXTRA_DEFS})
set (EWS_LIBS EwsData juce::juce_audio_utils juce::juce_dsp)

if (EWS_PLUGIN)
    set (EWS_FORMATS VST3 Standalone)
    if (APPLE)
        list (APPEND EWS_FORMATS AU)
    endif()
    juce_add_plugin (EWS4
        PRODUCT_NAME "EWS-4"
        COMPANY_NAME "EWS Audio"
        BUNDLE_ID "com.ewsaudio.ews4"
        PLUGIN_MANUFACTURER_CODE Ewsa
        PLUGIN_CODE Ews4
        FORMATS ${EWS_FORMATS}
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        MICROPHONE_PERMISSION_ENABLED FALSE
        COPY_PLUGIN_AFTER_BUILD ${EWS_COPY})
    target_sources (EWS4 PRIVATE ${EWS_SOURCES})
    target_compile_definitions (EWS4 PUBLIC ${EWS_DEFS})
    target_link_libraries (EWS4 PRIVATE ${EWS_LIBS} PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endif()

if (EWS_TESTS)
    juce_add_console_app (EwsTests PRODUCT_NAME "EwsTests")
    target_sources (EwsTests PRIVATE Tests/Tests.cpp Tests/Demos.cpp ${EWS_SOURCES})
    target_compile_definitions (EwsTests PRIVATE ${EWS_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JucePlugin_Name="EWS-4" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=1 JucePlugin_IsMidiEffect=0)
    target_link_libraries (EwsTests PRIVATE ${EWS_LIBS} juce::juce_recommended_config_flags)
    if (UNIX AND NOT APPLE)
        target_link_libraries (EwsTests PRIVATE dl)
    endif()
    enable_testing()
    add_test (NAME ews COMMAND EwsTests)
endif()
