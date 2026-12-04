cmake_minimum_required(VERSION 3.25.0)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS deployment target")

# Keep the SDK build lean: we only need the core libraries + VSTGUI for the editor.
option(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES "Enable VST 3 Plug-in Examples" OFF)
option(SMTG_ENABLE_VST3_HOSTING_EXAMPLES "Enable VST 3 Hosting Examples" OFF)
option(SMTG_ENABLE_VSTGUI_SUPPORT "Enable VSTGUI Support" ON)

set(vst3sdk_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vst3sdk")
if(NOT EXISTS "${vst3sdk_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "VST3 SDK not found at ${vst3sdk_SOURCE_DIR}. Run: git submodule update --init --recursive")
endif()

# OBJCXX must be enabled here: VSTGUI calls enable_language(OBJCXX) from a
# subdirectory, which leaves CMAKE_OBJCXX_COMPILE_OBJECT unset on some CMake
# versions and breaks generation.
project(AeolianUnderstory
    VERSION 0.1.0
    LANGUAGES C CXX OBJCXX
    DESCRIPTION "Aeolian Understory — ambient granular bed (VST3)"
)

add_subdirectory(${vst3sdk_SOURCE_DIR} ${PROJECT_BINARY_DIR}/vst3sdk)
smtg_enable_vst3_sdk()

# Newer Apple libc++ marks wstring_convert deprecated; VSTGUI still uses it under -Werror.
foreach(_vstgui_tgt vstgui vstgui_uidescription vstgui_support)
    if(TARGET ${_vstgui_tgt})
        target_compile_options(${_vstgui_tgt} PRIVATE -Wno-deprecated-declarations)
    endif()
endforeach()

smtg_add_vst3plugin(AeolianUnderstory
    source/version.h
    source/cids.h
    source/paramids.h
    source/param_utils.h
    source/pitch_utils.h
    source/bypass_parameter.h
    source/display_bridge.h
    source/grain_engine.h
    source/harmony_engine.h
    source/midi_out.h
    source/spectral_analyzer.h
    source/waveform_view.h
    source/spectrogram_view.h
    source/harmony_status_view.h
    source/processor.h
    source/processor.cpp
    source/controller.h
    source/controller.cpp
    source/entry.cpp
    resource/editor.uidesc
)

target_link_libraries(AeolianUnderstory
    PRIVATE
        sdk
        vstgui_support
)

smtg_target_add_plugin_resources(AeolianUnderstory
    RESOURCES
        resource/editor.uidesc
        resource/bg_understory.jpg
        resource/bg_understory_2x.jpg
)

smtg_target_configure_version_file(AeolianUnderstory)

if(SMTG_MAC)
    smtg_target_set_bundle(AeolianUnderstory
        BUNDLE_IDENTIFIER nu.sty.xylophilist.AeolianUnderstory
        COMPANY_NAME "xylophilist"
    )
endif()
