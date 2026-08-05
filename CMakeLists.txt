cmake_minimum_required(VERSION 3.25.0)

set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "macOS deployment target")

# Keep the SDK build lean: we only need the core libraries.
option(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES "Enable VST 3 Plug-in Examples" OFF)
option(SMTG_ENABLE_VST3_HOSTING_EXAMPLES "Enable VST 3 Hosting Examples" OFF)
option(SMTG_ENABLE_VSTGUI_SUPPORT "Enable VSTGUI Support" OFF)

set(vst3sdk_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vst3sdk")
if(NOT EXISTS "${vst3sdk_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "VST3 SDK not found at ${vst3sdk_SOURCE_DIR}. Run: git submodule update --init --recursive")
endif()

project(AeolianUnderstory
    VERSION 0.1.0
    DESCRIPTION "Aeolian Understory — ambient granular bed (VST3)"
)

add_subdirectory(${vst3sdk_SOURCE_DIR} ${PROJECT_BINARY_DIR}/vst3sdk)
smtg_enable_vst3_sdk()

smtg_add_vst3plugin(AeolianUnderstory
    source/version.h
    source/cids.h
    source/paramids.h
    source/processor.h
    source/processor.cpp
    source/controller.h
    source/controller.cpp
    source/entry.cpp
)

target_link_libraries(AeolianUnderstory
    PRIVATE
        sdk
)

smtg_target_configure_version_file(AeolianUnderstory)

if(SMTG_MAC)
    smtg_target_set_bundle(AeolianUnderstory
        BUNDLE_IDENTIFIER nu.sty.xylophilist.AeolianUnderstory
        COMPANY_NAME "xylophilist"
    )
endif()
