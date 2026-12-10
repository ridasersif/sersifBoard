cmake_minimum_required(VERSION 3.12)
cmake_policy(VERSION 3.12)

file(GLOB_RECURSE sersif_board_sources *.cpp *.h)

if(NOT ENABLE_AUDIO)
    list(FILTER sersif_board_sources EXCLUDE REGEX "${PROJECT_SOURCE_DIR}/src/core/audio/.*" )
    list(FILTER sersif_board_sources EXCLUDE REGEX "${PROJECT_SOURCE_DIR}/src/core/control/AudioController.cpp" )
endif()
set(sersif_board_include_dirs "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(sersif-board-core STATIC ${sersif_board_sources})
target_compile_features(sersif-board-core PUBLIC ${PROJECT_CXX_FEATURES})
target_compile_features(sersif-board-core PUBLIC cxx_std_23)
target_link_libraries(sersif-board-core
        PRIVATE srb::util ${sersif_board_LDFLAGS}
        PUBLIC srb::defaults srb::external_modules
        )
target_include_directories(sersif-board-core PUBLIC ${sersif_board_include_dirs})
add_library(srb::core ALIAS sersif-board-core)
