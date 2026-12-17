cmake_minimum_required(VERSION 3.24)
project(QFlutter VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui OpenGL)

set(FLUTTER_EMBEDDER_ROOT
  "${CMAKE_CURRENT_SOURCE_DIR}/flutter_embedder_sdk"
  CACHE PATH "Flutter embedder SDK root"
)
# Self-heal a stale/empty cache entry (set(... CACHE ...) never overwrites an existing cache value).
if(NOT FLUTTER_EMBEDDER_ROOT)
  set(FLUTTER_EMBEDDER_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/flutter_embedder_sdk"
    CACHE PATH "Flutter embedder SDK root" FORCE
  )
endif()
message(STATUS "FLUTTER_EMBEDDER_ROOT = ${FLUTTER_EMBEDDER_ROOT}")

# Derived value: keep as a normal variable so it cannot go stale as "/include" in CMakeCache.
set(FLUTTER_EMBEDDER_INCLUDE_DIR "${FLUTTER_EMBEDDER_ROOT}/include")
message(STATUS "FLUTTER_EMBEDDER_INCLUDE_DIR = ${FLUTTER_EMBEDDER_INCLUDE_DIR}")

# Platform/architecture tag for the embedder SDK binary layout, e.g. windows-x64.
set(_flutter_embedder_platform "")
if(WIN32)
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_flutter_embedder_platform "windows-x64")
  else()
    set(_flutter_embedder_platform "windows-x86")
  endif()
elseif(APPLE)
  set(_flutter_embedder_platform "macos-x64")
elseif(UNIX)
  set(_flutter_embedder_platform "linux-x64")
endif()

# Default SDK layout: lib/<platform>/<debug|release>/flutter_engine.dll + icudtl.dat
# (legacy flat lib/ paths are still accepted as a fallback).
set(_flutter_engine_candidates "")
if(_flutter_embedder_platform)
  foreach(_variant debug release profile)
    if(WIN32)
      list(APPEND _flutter_engine_candidates
        "${FLUTTER_EMBEDDER_ROOT}/lib/${_flutter_embedder_platform}/${_variant}/flutter_engine.dll")
    elseif(APPLE)
      list(APPEND _flutter_engine_candidates
        "${FLUTTER_EMBEDDER_ROOT}/lib/${_flutter_embedder_platform}/${_variant}/libflutter_engine.dylib")
    elseif(UNIX)
      list(APPEND _flutter_engine_candidates
        "${FLUTTER_EMBEDDER_ROOT}/lib/${_flutter_embedder_platform}/${_variant}/libflutter_engine.so")
    endif()
  endforeach()
endif()
if(WIN32)
  list(APPEND _flutter_engine_candidates "${FLUTTER_EMBEDDER_ROOT}/lib/flutter_engine.dll")
elseif(APPLE)
  list(APPEND _flutter_engine_candidates "${FLUTTER_EMBEDDER_ROOT}/lib/libflutter_engine.dylib")
elseif(UNIX)
  list(APPEND _flutter_engine_candidates "${FLUTTER_EMBEDDER_ROOT}/lib/libflutter_engine.so")
endif()

set(FLUTTER_ENGINE_LIBRARY "" CACHE FILEPATH "Path to Flutter engine shared library")
# Default to the engine library bundled in the SDK when not specified, and
# re-detect when a stale cache entry points to a file that no longer exists.
if(NOT FLUTTER_ENGINE_LIBRARY OR NOT EXISTS "${FLUTTER_ENGINE_LIBRARY}")
  foreach(_candidate IN LISTS _flutter_engine_candidates)
    if(EXISTS "${_candidate}")
      set(FLUTTER_ENGINE_LIBRARY
        "${_candidate}"
        CACHE FILEPATH "Path to Flutter engine shared library" FORCE
      )
      break()
    endif()
  endforeach()
endif()
message(STATUS "FLUTTER_ENGINE_LIBRARY = ${FLUTTER_ENGINE_LIBRARY}")

# Resolve icudtl.dat from the same directory as the engine first, then the
# platform/mode SDK directory, then the legacy flat lib/ layout.
set(_qflutter_icu_candidates "")
if(FLUTTER_ENGINE_LIBRARY)
  get_filename_component(_flutter_engine_dir "${FLUTTER_ENGINE_LIBRARY}" DIRECTORY)
  list(APPEND _qflutter_icu_candidates "${_flutter_engine_dir}/icudtl.dat")
endif()
if(_flutter_embedder_platform)
  foreach(_variant debug release profile)
    list(APPEND _qflutter_icu_candidates
      "${FLUTTER_EMBEDDER_ROOT}/lib/${_flutter_embedder_platform}/${_variant}/icudtl.dat")
  endforeach()
endif()
list(APPEND _qflutter_icu_candidates "${FLUTTER_EMBEDDER_ROOT}/lib/icudtl.dat")

set(QFLUTTER_ICU_DATA "")
foreach(_candidate IN LISTS _qflutter_icu_candidates)
  if(EXISTS "${_candidate}")
    set(QFLUTTER_ICU_DATA "${_candidate}")
    break()
  endif()
endforeach()
message(STATUS "QFLUTTER_ICU_DATA = ${QFLUTTER_ICU_DATA}")

if(NOT EXISTS "${FLUTTER_EMBEDDER_INCLUDE_DIR}/embedder.h")
  message(FATAL_ERROR "Set FLUTTER_EMBEDDER_ROOT to a directory containing include/embedder.h")
endif()
if(NOT EXISTS "${FLUTTER_ENGINE_LIBRARY}")
  message(FATAL_ERROR
    "Set FLUTTER_ENGINE_LIBRARY to the platform Flutter embedder library "
    "(expected e.g. ${FLUTTER_EMBEDDER_ROOT}/lib/${_flutter_embedder_platform}/debug/flutter_engine.dll)")
endif()

add_executable(qflutter
  src/main.cpp
  src/QFlutterApplication.cpp
  src/FlutterEngineManager.cpp
  src/FlutterViewManager.cpp
  src/QtWindowManager.cpp
  src/FlutterRenderer.cpp
  src/FlutterTaskRunner.cpp
  src/FlutterVsyncScheduler.cpp
  src/FlutterPlatformChannel.cpp
  src/plugins/FlutterMethodCodec.cpp
  src/plugins/FlutterPlugin.cpp
  src/plugins/PluginLoader.cpp
  src/plugins/TextInputPlugin.cpp
  src/plugins/WindowPlugin.cpp
  src/QtWindow.cpp
  src/log/log.cpp
  include/QFlutterApplication.h
  include/FlutterEngineManager.h
  include/FlutterViewManager.h
  include/QtWindowManager.h
  include/FlutterRenderer.h
  include/FlutterTaskRunner.h
  include/FlutterVsyncScheduler.h
  include/FlutterPlatformChannel.h
  include/QtWindow.h
  include/plugins/FlutterPlugin.h
  include/plugins/FlutterMethodCodec.h
  include/plugins/PluginLoader.h
  include/plugins/TextInputPlugin.h
  include/plugins/WindowPlugin.h
  include/log/log.h
)

set_target_properties(qflutter PROPERTIES OUTPUT_NAME "QFlutter")

target_include_directories(qflutter PRIVATE
  "${FLUTTER_EMBEDDER_INCLUDE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_definitions(qflutter PRIVATE
  QFLUTTER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(qflutter PRIVATE
  Qt6::Core Qt6::Gui Qt6::OpenGL
  "${FLUTTER_ENGINE_LIBRARY}"
)

if(WIN32)
  target_link_libraries(qflutter PRIVATE opengl32)
elseif(APPLE)
  find_library(OPENGL_FRAMEWORK OpenGL REQUIRED)
  target_link_libraries(qflutter PRIVATE "${OPENGL_FRAMEWORK}")
elseif(UNIX)
  find_package(OpenGL REQUIRED)
  target_link_libraries(qflutter PRIVATE OpenGL::GL dl pthread)
endif()

# --- Runtime deployment ------------------------------------------------------
# Keep the engine library, ICU data and Flutter assets beside the executable so
# the app can be launched directly from build/<preset>/ without extra PATH setup.
set(_qflutter_runtime_files "")
if(WIN32)
  list(APPEND _qflutter_runtime_files "${FLUTTER_ENGINE_LIBRARY}")
endif()
if(QFLUTTER_ICU_DATA)
  list(APPEND _qflutter_runtime_files "${QFLUTTER_ICU_DATA}")
endif()
foreach(_file IN LISTS _qflutter_runtime_files)
  add_custom_command(TARGET qflutter POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_file}" "$<TARGET_FILE_DIR:qflutter>"
    COMMENT "Copying ${_file} to the runtime directory"
  )
endforeach()

set(QFLUTTER_FLUTTER_ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/flutter_app/build/flutter_assets")
if(EXISTS "${QFLUTTER_FLUTTER_ASSETS_DIR}")
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(_copy_assets_if_changed copy_directory_if_different)
  else()
    set(_copy_assets_if_changed copy_directory)
  endif()
  # Sync on every build so a Dart-only rebuild (flutter build bundle) also
  # reaches the runtime directory even when the C++ target did not relink.
  add_custom_target(qflutter_sync_assets ALL
    COMMAND ${CMAKE_COMMAND} -E ${_copy_assets_if_changed}
            "${QFLUTTER_FLUTTER_ASSETS_DIR}"
            "$<TARGET_FILE_DIR:qflutter>/flutter_assets"
    DEPENDS qflutter
    COMMENT "Syncing Flutter assets to the runtime directory"
    VERBATIM
  )
else()
  message(WARNING
    "Flutter assets not found at ${QFLUTTER_FLUTTER_ASSETS_DIR}. "
    "Run: cd flutter_app && flutter pub get && flutter build bundle")
endif()

# --- AOT bundle (optional) ----------------------------------------------------
# Build once with:
#   cd flutter_app
#   flutter assemble --output=build/aot_bundle \
#     -dTargetPlatform=windows-x64 -dBuildMode=release \
#     -dTargetFile=lib/main.dart release_bundle_windows-x64_assets
# The bundle is synced to <runtime>/flutter_aot/{app.so,flutter_assets} so the
# app can be launched in AOT mode with: QFlutter.exe --mode aot
set(QFLUTTER_AOT_BUNDLE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/flutter_app/build/aot_bundle")
set(QFLUTTER_AOT_APP_SO "${QFLUTTER_AOT_BUNDLE_DIR}/windows/app.so")
if(EXISTS "${QFLUTTER_AOT_APP_SO}" AND EXISTS "${QFLUTTER_AOT_BUNDLE_DIR}/flutter_assets")
  if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(_copy_aot_dir_if_changed copy_directory_if_different)
  else()
    set(_copy_aot_dir_if_changed copy_directory)
  endif()
  add_custom_target(qflutter_sync_aot_assets ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:qflutter>/flutter_aot"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${QFLUTTER_AOT_APP_SO}"
            "$<TARGET_FILE_DIR:qflutter>/flutter_aot/app.so"
    COMMAND ${CMAKE_COMMAND} -E ${_copy_aot_dir_if_changed}
            "${QFLUTTER_AOT_BUNDLE_DIR}/flutter_assets"
            "$<TARGET_FILE_DIR:qflutter>/flutter_aot/flutter_assets"
    DEPENDS qflutter
    COMMENT "Syncing Flutter AOT bundle (app.so + flutter_assets) to the runtime directory"
    VERBATIM
  )
else()
  message(STATUS
    "Flutter AOT bundle not found at ${QFLUTTER_AOT_BUNDLE_DIR}; "
    "build it with flutter assemble to enable '--mode aot'")
endif()

# Optional convenience target: `cmake --build <build-dir> --target deploy`
# copies the Qt runtime DLLs next to the executable (Windows only).
if(WIN32)
  find_program(WINDEPLOYQT_EXECUTABLE windeployqt
    HINTS "${QT6_INSTALL_PREFIX}/bin" "${Qt6_DIR}/../../../bin")
  if(WINDEPLOYQT_EXECUTABLE)
    add_custom_target(deploy
      COMMAND "${WINDEPLOYQT_EXECUTABLE}" --no-translations --no-system-d3d-compiler
              --no-opengl-sw "$<TARGET_FILE:qflutter>"
      DEPENDS qflutter
      COMMENT "Deploying Qt runtime next to QFlutter.exe"
      VERBATIM
    )
  endif()
endif()

