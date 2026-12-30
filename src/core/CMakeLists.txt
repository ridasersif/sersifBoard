cmake_minimum_required(VERSION 3.12)
cmake_policy(VERSION 3.12)

file(GLOB_RECURSE sersif_board_sources *.cpp *.h)

if(NOT ENABLE_AUDIO)
    list(FILTER sersif_board_sources EXCLUDE REGEX "${PROJECT_SOURCE_DIR}/src/core/audio/.*" )
    list(FILTER sersif_board_sources EXCLUDE REGEX "${PROJECT_SOURCE_DIR}/src/core/control/AudioController.cpp" )
endif()
set(sersif_board_include_dirs "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(sersif-board-core STATIC ${sersif_board_sources})
if(CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT MSVC)
    file(GLOB sersif_size_opt_sources
        "${CMAKE_CURRENT_SOURCE_DIR}/extensions/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/extensions/webview/*.cpp"
    )
    list(APPEND sersif_size_opt_sources
        "${CMAKE_CURRENT_SOURCE_DIR}/control/WorkspaceManager.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/Floating3DOverlayController.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/Floating3DInspectorPanel.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/ExtensionShapesDrawer.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/NewBoardHub.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/SersifSettingsModal.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/dialog/AboutDialog.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/dialog/ExportDialog.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/dialog/FormatDialog.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/dialog/LanguageConfigGui.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/dialog/PageTemplateDialog.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/sidebar/ExtensionsSidebarPage.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/gui/sidebar/SersifProjectsSidebarPage.cpp"
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/gui/WelcomeScreen.cpp")
        list(APPEND sersif_size_opt_sources "${CMAKE_CURRENT_SOURCE_DIR}/gui/WelcomeScreen.cpp")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/gui/toolbarMenubar/ExtensionToolButton.cpp")
        list(APPEND sersif_size_opt_sources "${CMAKE_CURRENT_SOURCE_DIR}/gui/toolbarMenubar/ExtensionToolButton.cpp")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/gui/sidebar/ExtensionDetailsDialog.cpp")
        list(APPEND sersif_size_opt_sources "${CMAKE_CURRENT_SOURCE_DIR}/gui/sidebar/ExtensionDetailsDialog.cpp")
    endif()
    set_source_files_properties(${sersif_size_opt_sources} PROPERTIES
        COMPILE_OPTIONS "-Os;-ffunction-sections;-fdata-sections"
    )
endif()
target_compile_features(sersif-board-core PUBLIC ${PROJECT_CXX_FEATURES})
target_compile_features(sersif-board-core PUBLIC cxx_std_23)
target_link_libraries(sersif-board-core
        PRIVATE srb::util ${sersif_board_LDFLAGS}
        PUBLIC srb::defaults srb::external_modules
        )
target_include_directories(sersif-board-core PUBLIC ${sersif_board_include_dirs})
add_library(srb::core ALIAS sersif-board-core)
