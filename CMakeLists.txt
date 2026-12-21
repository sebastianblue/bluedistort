cmake_minimum_required(VERSION 3.22)

project(PortaWarp VERSION 1.0.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)

include(FetchContent)

# Reuse a local JUCE checkout if one is given (-DFETCHCONTENT_SOURCE_DIR_JUCE=...),
# otherwise download JUCE 8.0.13.
FetchContent_Declare(
  JUCE
  URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.13.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(PortaWarp
  VERSION 1.1.1
  COMPANY_NAME "Sebastian Blue"
  BUNDLE_ID "com.sebastianblue.portawarp"
  PLUGIN_MANUFACTURER_CODE Seho
  PLUGIN_CODE PWrp
  FORMATS AU
  PRODUCT_NAME "Porta Warp"
  PLUGIN_NAME "Porta Warp"
  DESCRIPTION "4-track preamp, bias drive, tape warble, chorus and gated room for guitar"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  AU_MAIN_TYPE kAudioUnitType_Effect
)

juce_generate_juce_header(PortaWarp)

target_sources(PortaWarp PRIVATE
  Source/PluginProcessor.cpp
  Source/PluginProcessor.h
  Source/PluginEditor.cpp
  Source/PluginEditor.h
  Source/DSP.h
  Source/Params.h
  Source/Preamp424.h
  Source/Tape424.h
  Source/BBD.h
  Source/BlueRoom.h
  Source/BlueHost.h
  Source/Weird.h
  Source/Weather.h
)

target_compile_features(PortaWarp PRIVATE cxx_std_17)

target_compile_definitions(PortaWarp PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_REPORT_APP_USAGE=0
)

target_link_libraries(PortaWarp
  PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ---- Blue Room: the 220A splicing partner as its own plugin (shares the engine and the ink UI)
juce_add_plugin(BlueRoom
  VERSION 1.0.1
  COMPANY_NAME "Sebastian Blue"
  BUNDLE_ID "com.sebastianblue.blueroom"
  PLUGIN_MANUFACTURER_CODE Seho
  PLUGIN_CODE BRom
  FORMATS AU
  PRODUCT_NAME "Blue Room"
  PLUGIN_NAME "Blue Room"
  DESCRIPTION "A live splicing partner: listens, keeps your playing, and plays it back in grains"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  AU_MAIN_TYPE kAudioUnitType_Effect
)
juce_generate_juce_header(BlueRoom)
target_sources(BlueRoom PRIVATE
  Source/BlueRoomPlugin.cpp
  Source/BlueRoomPlugin.h
  Source/BlueHost.h
  Source/PluginEditor.cpp
  Source/PluginProcessor.cpp
)
target_compile_features(BlueRoom PRIVATE cxx_std_17)
target_compile_definitions(BlueRoom PUBLIC
  PW_NO_PLUGIN_ENTRY=1
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_REPORT_APP_USAGE=0
)
target_link_libraries(BlueRoom
  PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# ---- Buffering: a perceptual codec run over a bad network, in a 1995 window
juce_add_plugin(Buffering
  VERSION 1.0.0
  COMPANY_NAME "Sebastian Blue"
  BUNDLE_ID "com.sebastianblue.buffering"
  PLUGIN_MANUFACTURER_CODE Seho
  PLUGIN_CODE Bufr
  FORMATS AU
  PRODUCT_NAME "Buffering"
  PLUGIN_NAME "Buffering"
  DESCRIPTION "Transform-codec loss, bit-rate starvation and bursty packet loss"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE
  AU_MAIN_TYPE kAudioUnitType_Effect
)
juce_generate_juce_header(Buffering)
target_sources(Buffering PRIVATE
  Source/Buffering/BufferingProcessor.cpp
  Source/Buffering/BufferingEditor.cpp
  Source/Buffering/BufferingEditor.h
  Source/Buffering/BufferingPlugin.h
  Source/Buffering/Codec.h
)
target_compile_features(Buffering PRIVATE cxx_std_17)
target_compile_definitions(Buffering PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_REPORT_APP_USAGE=0
)
target_link_libraries(Buffering
  PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

# offline render test (not part of the plugin)
option(PORTAWARP_TESTS "Build the offline render test" OFF)
if(PORTAWARP_TESTS)
  add_executable(RenderTest test/RenderTest.cpp)
  target_link_libraries(RenderTest PRIVATE PortaWarp juce::juce_recommended_config_flags)
  target_include_directories(RenderTest PRIVATE $<TARGET_PROPERTY:PortaWarp,INCLUDE_DIRECTORIES>)
  target_compile_definitions(RenderTest PRIVATE $<TARGET_PROPERTY:PortaWarp,COMPILE_DEFINITIONS>)
  target_compile_features(RenderTest PRIVATE cxx_std_17)
  target_link_libraries(RenderTest PRIVATE "-framework Cocoa" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMIDI"
    "-framework Accelerate" "-framework IOKit" "-framework QuartzCore" "-framework Security" "-framework WebKit" "-framework Metal"
    "-framework CoreAudioKit" "-framework AudioUnit" "-framework Foundation" "-framework AVFoundation" "-framework DiscRecording" "-framework CoreImage" "-framework UniformTypeIdentifiers")

  add_executable(BufferingTest test/BufferingTest.cpp)
  target_link_libraries(BufferingTest PRIVATE Buffering juce::juce_recommended_config_flags)
  target_include_directories(BufferingTest PRIVATE $<TARGET_PROPERTY:Buffering,INCLUDE_DIRECTORIES>)
  target_compile_definitions(BufferingTest PRIVATE $<TARGET_PROPERTY:Buffering,COMPILE_DEFINITIONS>)
  target_compile_features(BufferingTest PRIVATE cxx_std_17)
  target_link_libraries(BufferingTest PRIVATE "-framework Cocoa" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMIDI"
    "-framework Accelerate" "-framework IOKit" "-framework QuartzCore" "-framework Security" "-framework WebKit" "-framework Metal"
    "-framework CoreAudioKit" "-framework AudioUnit" "-framework Foundation" "-framework AVFoundation" "-framework DiscRecording" "-framework CoreImage" "-framework UniformTypeIdentifiers")
endif()
