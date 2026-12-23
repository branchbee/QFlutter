cmake_minimum_required(VERSION 3.24)
project(QFlutter VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui OpenGL Multimedia)  # QAudioBufferOutput 需要 Qt 6.8+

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

# Application icon: PNG sizes embedded through qflutter.qrc (used for every
# window / taskbar entry at runtime) and a Windows .ico linked into the exe.
set(QFLUTTER_ICON_SOURCES resources/qflutter.qrc)
if(WIN32)
  enable_language(RC)
  list(APPEND QFLUTTER_ICON_SOURCES resources/app.rc)
endif()

add_executable(qflutter
  src/main.cpp
  ${QFLUTTER_ICON_SOURCES}
  src/QFlutterApplication.cpp
  src/FlutterEngineManager.cpp
  src/FlutterViewManager.cpp
  src/QtWindowManager.cpp
  src/FlutterRenderer.cpp
  src/FlutterTaskRunner.cpp
  src/FlutterVsyncScheduler.cpp
  src/FlutterPlatformChannel.cpp
  src/TextureFrame.cpp
  src/TextureManager.cpp
  src/plugins/AppLifecycle.cpp
  src/plugins/AudioPlugin.cpp
  src/plugins/ClipboardPlugin.cpp
  src/plugins/CodecTestPlugin.cpp
  src/plugins/FlutterJSONMethodCodec.cpp
  src/plugins/FlutterMethodCodec.cpp
  src/plugins/FlutterPlugin.cpp
  src/plugins/JSONMessageCodec.cpp
  src/plugins/LifecyclePlugin.cpp
  src/plugins/LocalizationPlugin.cpp
  src/plugins/LocaleResolver.cpp
  src/plugins/MouseCursorPlugin.cpp
  src/plugins/SettingsPlugin.cpp
  src/plugins/SpectrumAnalyzer.cpp
  src/plugins/StandardMessageCodec.cpp
  src/plugins/SystemSettings.cpp
  src/plugins/PluginLoader.cpp
  src/plugins/TextInputPlugin.cpp
  src/plugins/TextureDemoRenderer.cpp
  src/plugins/TexturePlugin.cpp
  src/plugins/VideoFrameConverter.cpp
  src/plugins/VideoPacing.cpp
  src/plugins/VideoPlugin.cpp
  src/plugins/VideoSession.cpp
  src/plugins/WebTexturePlugin.cpp
  src/plugins/WebViewTexture.cpp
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
  include/TextureFrame.h
  include/TextureManager.h
  include/QtWindow.h
  include/plugins/AppLifecycle.h
  include/plugins/AudioPlugin.h
  include/plugins/ClipboardPlugin.h
  include/plugins/CodecTestPlugin.h
  include/plugins/FlutterPlugin.h
  include/plugins/FlutterJSONMethodCodec.h
  include/plugins/FlutterMethodCodec.h
  include/plugins/JSONMessageCodec.h
  include/plugins/LifecyclePlugin.h
  include/plugins/LocalizationPlugin.h
  include/plugins/LocaleResolver.h
  include/plugins/MouseCursorPlugin.h
  include/plugins/SettingsPlugin.h
  include/plugins/SpectrumAnalyzer.h
  include/plugins/StandardMessageCodec.h
  include/plugins/SystemSettings.h
  include/plugins/PluginLoader.h
  include/plugins/TextInputPlugin.h
  include/plugins/TextureDemoRenderer.h
  include/plugins/TexturePlugin.h
  include/plugins/VideoFrameConverter.h
  include/plugins/VideoPacing.h
  include/plugins/VideoPlugin.h
  include/plugins/VideoSession.h
  include/plugins/WebTexturePlugin.h
  include/plugins/WebViewTexture.h
  include/WebView2WinRt.h
  include/plugins/WindowPlugin.h
  include/log/log.h
)

set_target_properties(qflutter PROPERTIES OUTPUT_NAME "QFlutter")

target_include_directories(qflutter PRIVATE
  "${FLUTTER_EMBEDDER_INCLUDE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
if(WIN32)
  # Vendored WebView2 SDK headers (WebView2.h). The loader DLL is copied beside
  # the executable below; the runtime itself is installed with Edge/Windows.
  target_include_directories(qflutter PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2"
  )
endif()

target_compile_definitions(qflutter PRIVATE
  QFLUTTER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(qflutter PRIVATE
  Qt6::Core Qt6::Gui Qt6::OpenGL Qt6::Multimedia
  "${FLUTTER_ENGINE_LIBRARY}"
)

if(WIN32)
  # d3d11/dxgi for the WebView2 GPU readback path; ole32 for COM/WinRT,
  # uuid for GUID constants, gdi32/user32 for the offscreen host window.
  target_link_libraries(qflutter PRIVATE
    opengl32 d3d11 dxgi ole32 uuid user32 gdi32 advapi32 comdlg32 shell32
  )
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
  # WebView2 loader DLL (the runtime is provided by the installed Edge WebView2
  # Runtime; WebViewTexture loads this DLL dynamically at runtime).
  set(_qflutter_webview2_loader
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/x64/WebView2Loader.dll")
  if(EXISTS "${_qflutter_webview2_loader}")
    list(APPEND _qflutter_runtime_files "${_qflutter_webview2_loader}")
  endif()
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

# --- Flutter bundle (pre-build) ----------------------------------------------
# Run `flutter build bundle` in flutter_app before syncing assets, so a normal
# `cmake --build` also recompiles Dart code (flutter_assets/kernel_blob.bin)
# instead of requiring a manual build first. The command only re-runs when
# pubspec.yaml or a Dart source under lib/ changes (stamp file).
option(QFLUTTER_BUILD_BUNDLE "Run 'flutter build bundle' during the build" ON)
set(QFLUTTER_APP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/flutter_app")
set(FLUTTER_EXECUTABLE "" CACHE FILEPATH "Path to the flutter executable")
if(NOT FLUTTER_EXECUTABLE OR NOT EXISTS "${FLUTTER_EXECUTABLE}")
  find_program(_qflutter_flutter_program NAMES flutter flutter.bat
    HINTS "$ENV{FLUTTER_ROOT}/bin" "$ENV{FLUTTER_HOME}/bin" "$ENV{FLUTTER_SDK}/bin"
  )
  if(_qflutter_flutter_program)
    set(FLUTTER_EXECUTABLE "${_qflutter_flutter_program}"
      CACHE FILEPATH "Path to the flutter executable" FORCE
    )
  endif()
endif()
message(STATUS "FLUTTER_EXECUTABLE = ${FLUTTER_EXECUTABLE}")

set(_qflutter_bundle_target "")
if(QFLUTTER_BUILD_BUNDLE AND FLUTTER_EXECUTABLE AND EXISTS "${QFLUTTER_APP_DIR}/pubspec.yaml")
  file(GLOB_RECURSE _qflutter_dart_sources CONFIGURE_DEPENDS
    "${QFLUTTER_APP_DIR}/lib/*.dart"
  )
  set(_qflutter_bundle_inputs "${QFLUTTER_APP_DIR}/pubspec.yaml" ${_qflutter_dart_sources})
  # Include optional config/asset inputs if present.
  foreach(_extra IN ITEMS pubspec.lock analysis_options.yaml)
    if(EXISTS "${QFLUTTER_APP_DIR}/${_extra}")
      list(APPEND _qflutter_bundle_inputs "${QFLUTTER_APP_DIR}/${_extra}")
    endif()
  endforeach()
  if(EXISTS "${QFLUTTER_APP_DIR}/assets")
    file(GLOB_RECURSE _qflutter_asset_files CONFIGURE_DEPENDS
      "${QFLUTTER_APP_DIR}/assets/*")
    list(APPEND _qflutter_bundle_inputs ${_qflutter_asset_files})
  endif()

  set(QFLUTTER_BUNDLE_STAMP "${CMAKE_CURRENT_BINARY_DIR}/flutter_bundle.stamp")
  add_custom_command(
    OUTPUT "${QFLUTTER_BUNDLE_STAMP}"
    COMMAND "${FLUTTER_EXECUTABLE}" build bundle
    COMMAND ${CMAKE_COMMAND} -E touch "${QFLUTTER_BUNDLE_STAMP}"
    WORKING_DIRECTORY "${QFLUTTER_APP_DIR}"
    DEPENDS ${_qflutter_bundle_inputs}
    COMMENT "Building Flutter bundle (flutter build bundle)"
    VERBATIM
  )
  add_custom_target(qflutter_bundle DEPENDS "${QFLUTTER_BUNDLE_STAMP}")
  set(_qflutter_bundle_target qflutter_bundle)
elseif(QFLUTTER_BUILD_BUNDLE AND NOT FLUTTER_EXECUTABLE)
  message(WARNING
    "flutter executable not found; skipping automatic 'flutter build bundle'. "
    "Set -DFLUTTER_EXECUTABLE=<path to flutter> or run it manually in flutter_app/")
endif()

set(QFLUTTER_FLUTTER_ASSETS_DIR "${QFLUTTER_APP_DIR}/build/flutter_assets")
if(EXISTS "${QFLUTTER_FLUTTER_ASSETS_DIR}" OR _qflutter_bundle_target)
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
    DEPENDS qflutter ${_qflutter_bundle_target}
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

# --- Codec unit tests (Qt Core only, no Flutter embedder required) -----------
include(CTest)
if(BUILD_TESTING)
  add_executable(qflutter_codec_tests
    tests/codec_tests.cpp
    src/plugins/FlutterJSONMethodCodec.cpp
    src/plugins/FlutterMethodCodec.cpp
    src/plugins/JSONMessageCodec.cpp
    src/plugins/StandardMessageCodec.cpp
  )
  target_include_directories(qflutter_codec_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  )
  target_link_libraries(qflutter_codec_tests PRIVATE Qt6::Core)
  add_test(NAME codec_tests COMMAND qflutter_codec_tests)

  add_executable(qflutter_plugin_tests
    tests/plugin_tests.cpp
    src/plugins/AppLifecycle.cpp
    src/plugins/JSONMessageCodec.cpp
    src/plugins/LocaleResolver.cpp
    src/plugins/StandardMessageCodec.cpp
    src/plugins/SystemSettings.cpp
  )
  target_include_directories(qflutter_plugin_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${FLUTTER_EMBEDDER_INCLUDE_DIR}"
  )
  target_link_libraries(qflutter_plugin_tests PRIVATE Qt6::Core)
  add_test(NAME plugin_tests COMMAND qflutter_plugin_tests)

  add_executable(qflutter_texture_tests
    tests/texture_tests.cpp
    src/TextureFrame.cpp
    src/plugins/TextureDemoRenderer.cpp
  )
  target_include_directories(qflutter_texture_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  )
  target_link_libraries(qflutter_texture_tests PRIVATE Qt6::Core Qt6::Gui)
  add_test(NAME texture_tests COMMAND qflutter_texture_tests)
  set_tests_properties(texture_tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  )

  add_executable(qflutter_spectrum_tests
    tests/spectrum_tests.cpp
    src/plugins/SpectrumAnalyzer.cpp
  )
  target_include_directories(qflutter_spectrum_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  )
  add_test(NAME spectrum_tests COMMAND qflutter_spectrum_tests)

  add_executable(qflutter_video_tests
    tests/video_tests.cpp
    src/plugins/VideoFrameConverter.cpp
    src/plugins/VideoPacing.cpp
  )
  target_include_directories(qflutter_video_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  )
  target_link_libraries(qflutter_video_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Multimedia)
  add_test(NAME video_tests COMMAND qflutter_video_tests)
  set_tests_properties(video_tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  )

  add_executable(qflutter_clipboard_tests
    tests/clipboard_tests.cpp
    src/plugins/ClipboardPlugin.cpp
    src/plugins/FlutterMethodCodec.cpp
    src/plugins/FlutterPlugin.cpp
    src/plugins/StandardMessageCodec.cpp
    src/log/log.cpp
  )
  target_include_directories(qflutter_clipboard_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
  )
  target_link_libraries(qflutter_clipboard_tests PRIVATE Qt6::Core Qt6::Gui)
  add_test(NAME clipboard_tests COMMAND qflutter_clipboard_tests)
  set_tests_properties(clipboard_tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
  )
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

