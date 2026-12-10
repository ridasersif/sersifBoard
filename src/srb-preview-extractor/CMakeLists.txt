## sersif-board-thumbnailer executable ##

if (WIN32)
  # Windows does not support the thumbnailer like this
  return ()
endif ()

add_definitions (-DBUILD_THUMBNAILER)

if (DEV_ENABLE_GCOV)
  add_compile_options("--coverage")
  add_link_options("--coverage")
endif (DEV_ENABLE_GCOV)

add_executable (sersif-board-thumbnailer
        sersifboard-thumbnailer.cpp
        "${PROJECT_SOURCE_DIR}/src/util/GzUtil.cpp"
        "${PROJECT_SOURCE_DIR}/src/util/PlaceholderString.cpp"
        "${PROJECT_SOURCE_DIR}/src/util/StringUtils.cpp"
        "${PROJECT_SOURCE_DIR}/src/util/PathUtil.cpp"
        "${PROJECT_SOURCE_DIR}/src/util/Stacktrace.cpp"
        "${PROJECT_SOURCE_DIR}/src/util/SrbPreviewExtractor.cpp"
        )

target_compile_features (sersif-board-thumbnailer PRIVATE cxx_std_23)
target_link_libraries (sersif-board-thumbnailer
  util
  ${ZLIB_LIBRARIES}
  ${librsvg_LDFLAGS}
  ${Glib_LDFLAGS}
  ${ZIP_LDFLAGS}
  )

target_include_directories (sersif-board-thumbnailer PRIVATE ${librsvg_INCLUDE_DIRS})

## Install ##

install (TARGETS sersif-board-thumbnailer
  RUNTIME DESTINATION bin
  COMPONENT sersif-board-thumbnailer
)

## Desktop install targets ##

configure_file (sersifboard-thumbnailer.schemas sersifboard-thumbnailer.schemas COPYONLY)

add_custom_target (desktop-install-thumbnailer
  COMMAND "${PROJECT_SOURCE_DIR}/src/srb-preview-extractor/desktop-install.sh" install

  COMMENT "Install sersif-board-thumbnailer as srb/xoj file thumbnail generator"
  SOURCES sersif-board-thumbnailer sersifboard-thumbnailer.schemas desktop-install.sh
)

add_custom_target (desktop-uninstall-thumbnailer
  COMMAND "${PROJECT_SOURCE_DIR}/src/srb-preview-extractor/desktop-install.sh" uninstall

  COMMENT "Uninstall sersif-board-thumbnailer as srb/xoj file thumbnail generator"
  SOURCES sersif-board-thumbnailer sersifboard-thumbnailer.schemas desktop-install.sh
)
