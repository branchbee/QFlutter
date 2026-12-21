#!/usr/bin/env bash
# QFlutter Windows packaging script (run from Git Bash / MSYS2).
#
# What it does:
#   1. (Optional) Configures CMake if the build directory does not exist yet.
#   2. Builds all targets (host executable + Flutter bundle + runtime assets).
#   3. Runs the native ctest suite (unless --no-tests).
#   4. Stages dist/<name>/ with the executable, Flutter engine/assets and the
#      Qt runtime collected by windeployqt (Qt DLLs, plugins, FFmpeg, MinGW
#      compiler runtime).
#   5. Produces dist/<name>.zip.
#
# Run with --help for options.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

CONFIG="Debug"
BUILD_DIR=""
PKG_NAME=""
DIST_ROOT="$ROOT/dist"
QT_ROOT_ARG=""
MINGW_ARG=""
CMAKE_ARG=""
FLUTTER_ARG=""
JOBS="$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)"
RUN_BUILD=1
RUN_TESTS=1
INCLUDE_AOT=0
MAKE_ZIP=1

usage() {
  cat <<'EOF'
Usage: scripts/package.sh [options]

Options:
  --debug                  Build the Debug configuration (default).
  --release                Build the Release configuration.
  --config <name>          Explicit CMake build type (default: Debug).
  --build-dir <dir>        CMake build directory
                           (default: build/Desktop_Qt_6_12_1_MinGW_64_bit_<Config>).
  --name <name>            Package folder/zip name
                           (default: QFlutter-<config>-win64).
  --dist <dir>             Output root directory (default: <repo>/dist).
  --qt <dir>               Qt mingw_64 root (contains bin/windeployqt.exe).
  --mingw-bin <dir>        MinGW toolchain bin directory (g++.exe, mingw32-make.exe).
  --cmake <path>           cmake executable.
  --flutter <path>         flutter executable.
  -j, --jobs <n>           Parallel build jobs (default: CPU count).
  --skip-build             Reuse the existing build output (no cmake build).
  --no-tests               Skip ctest.
  --with-aot, --aot        Also include <build-dir>/flutter_aot (optional AOT bundle).
  --no-zip                 Keep only dist/<name>/, do not create the zip archive.
  -h, --help               Show this help.

Toolchain auto-detection order:
  Qt:      --qt, $QT_ROOT, $QFLUTTER_QT_DIR, CMakeCache CMAKE_PREFIX_PATH,
           common install locations (D:/software/QT, C:/Qt, D:/Qt).
  MinGW:   --mingw-bin, $MINGW_BIN, CMakeCache CMAKE_CXX_COMPILER, PATH,
           Qt's Tools/mingw*_64/bin.
  CMake:   --cmake, $CMAKE, PATH, CMakeCache, Qt's Tools/CMake*/bin.
  Flutter: --flutter, $FLUTTER_EXECUTABLE, CMakeCache FLUTTER_EXECUTABLE, PATH.

Examples:
  scripts/package.sh                       # debug build, tests, dist zip
  scripts/package.sh --skip-build          # repackage existing build output
  scripts/package.sh --release --no-tests  # release build without tests
EOF
}

# Convert a Windows path (D:/...) from CMakeCache to a Git Bash path (/d/...).
norm_path() {
  local p="$1"
  if [[ -z "$p" ]]; then
    return 0
  fi
  if [[ "$p" =~ ^[A-Za-z]:[\\/] ]]; then
    if command -v cygpath >/dev/null 2>&1; then
      cygpath -u "$p"
    else
      printf '%s\n' "$p"
    fi
  else
    printf '%s\n' "$p"
  fi
}

# Convert a Git Bash path to a Windows path with forward slashes (D:/...).
to_win() {
  local p="$1"
  if command -v cygpath >/dev/null 2>&1; then
    cygpath -m "$p"
  else
    printf '%s\n' "$p"
  fi
}

abs_from_root() {
  local p="$1"
  case "$p" in
    /*|[A-Za-z]:[\\/]*) printf '%s\n' "$p" ;;
    *) printf '%s/%s\n' "$ROOT" "$p" ;;
  esac
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --debug) CONFIG="Debug"; shift ;;
    --release) CONFIG="Release"; shift ;;
    --config)
      [[ $# -ge 2 ]] || { echo "error: --config requires a value" >&2; exit 2; }
      CONFIG="$2"; shift 2 ;;
    --build-dir)
      [[ $# -ge 2 ]] || { echo "error: --build-dir requires a value" >&2; exit 2; }
      BUILD_DIR="$2"; shift 2 ;;
    --name)
      [[ $# -ge 2 ]] || { echo "error: --name requires a value" >&2; exit 2; }
      PKG_NAME="$2"; shift 2 ;;
    --dist)
      [[ $# -ge 2 ]] || { echo "error: --dist requires a value" >&2; exit 2; }
      DIST_ROOT="$2"; shift 2 ;;
    --qt)
      [[ $# -ge 2 ]] || { echo "error: --qt requires a value" >&2; exit 2; }
      QT_ROOT_ARG="$2"; shift 2 ;;
    --mingw-bin)
      [[ $# -ge 2 ]] || { echo "error: --mingw-bin requires a value" >&2; exit 2; }
      MINGW_ARG="$2"; shift 2 ;;
    --cmake)
      [[ $# -ge 2 ]] || { echo "error: --cmake requires a value" >&2; exit 2; }
      CMAKE_ARG="$2"; shift 2 ;;
    --flutter)
      [[ $# -ge 2 ]] || { echo "error: --flutter requires a value" >&2; exit 2; }
      FLUTTER_ARG="$2"; shift 2 ;;
    -j|--jobs)
      [[ $# -ge 2 ]] || { echo "error: $1 requires a value" >&2; exit 2; }
      JOBS="$2"; shift 2 ;;
    --skip-build) RUN_BUILD=0; shift ;;
    --no-tests) RUN_TESTS=0; shift ;;
    --with-aot|--aot) INCLUDE_AOT=1; shift ;;
    --no-zip) MAKE_ZIP=0; shift ;;
    -h|--help) usage; exit 0 ;;
    *)
      echo "error: unknown option: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

# Normalize build type casing for readers, while keeping unknown types as given.
case "${CONFIG,,}" in
  debug) CONFIG="Debug" ;;
  release) CONFIG="Release" ;;
  relwithdebinfo) CONFIG="RelWithDebInfo" ;;
  minsizerel) CONFIG="MinSizeRel" ;;
esac

if [[ -z "$BUILD_DIR" ]]; then
  BUILD_DIR="$ROOT/build/Desktop_Qt_6_12_1_MinGW_64_bit_${CONFIG}"
else
  BUILD_DIR="$(abs_from_root "$BUILD_DIR")"
fi
DIST_ROOT="$(abs_from_root "$DIST_ROOT")"

CONFIG_LOWER="$(printf '%s' "$CONFIG" | tr '[:upper:]' '[:lower:]')"
if [[ -z "$PKG_NAME" ]]; then
  PKG_NAME="QFlutter-${CONFIG_LOWER}-win64"
fi
if [[ "$PKG_NAME" == *"/"* || "$PKG_NAME" == *"\\"* || "$PKG_NAME" == "." || "$PKG_NAME" == ".." ]]; then
  echo "error: invalid package name: $PKG_NAME" >&2
  exit 2
fi

cache_val() {
  local key="$1"
  if [[ -f "$BUILD_DIR/CMakeCache.txt" ]]; then
    sed -n "s/^${key}:[^=]*=//p" "$BUILD_DIR/CMakeCache.txt" | head -n 1
  fi
}

# --- Toolchain detection ------------------------------------------------------

# Qt
QT_ROOT=""
if [[ -n "$QT_ROOT_ARG" ]]; then
  [[ -f "$QT_ROOT_ARG/bin/windeployqt.exe" ]] || { echo "error: windeployqt.exe not found under --qt $QT_ROOT_ARG" >&2; exit 1; }
  QT_ROOT="$(norm_path "$QT_ROOT_ARG")"
else
  qt_candidates=()
  [[ -n "${QT_ROOT:-}" ]] && qt_candidates+=("$QT_ROOT")
  [[ -n "${QFLUTTER_QT_DIR:-}" ]] && qt_candidates+=("$QFLUTTER_QT_DIR")
  cached_prefix="$(cache_val CMAKE_PREFIX_PATH)"
  if [[ -n "$cached_prefix" ]]; then
    qt_candidates+=("${cached_prefix%%;*}")
  fi
  for d in /d/software/QT/*/mingw_64 /c/Qt/*/mingw_64 /d/Qt/*/mingw_64 "$ROOT/../QT"/*/mingw_64; do
    [[ -d "$d" ]] && qt_candidates+=("$d")
  done
  for c in "${qt_candidates[@]}"; do
    p="$(norm_path "$c")"
    p="${p%/}"
    if [[ -f "$p/bin/windeployqt.exe" ]]; then
      QT_ROOT="$p"
      break
    fi
  done
fi
if [[ -z "$QT_ROOT" ]]; then
  echo "error: could not locate Qt (mingw_64 with bin/windeployqt.exe). Pass --qt <dir> or set QT_ROOT." >&2
  exit 1
fi

# MinGW
MINGW_BIN=""
if [[ -n "$MINGW_ARG" ]]; then
  MINGW_BIN="$(norm_path "$MINGW_ARG")"
else
  mingw_candidates=()
  [[ -n "${MINGW_BIN:-}" ]] && mingw_candidates+=("$MINGW_BIN")
  [[ -n "${MINGW_HOME:-}" ]] && mingw_candidates+=("$MINGW_HOME/bin")
  cached_cxx="$(cache_val CMAKE_CXX_COMPILER)"
  if [[ -n "$cached_cxx" ]]; then
    mingw_candidates+=("$(dirname "$(norm_path "$cached_cxx")")")
  fi
  if command -v g++.exe >/dev/null 2>&1; then
    mingw_candidates+=("$(dirname "$(command -v g++.exe)")")
  elif command -v g++ >/dev/null 2>&1; then
    mingw_candidates+=("$(dirname "$(command -v g++)")")
  fi
  qt_base="$(cd "$QT_ROOT/../.." 2>/dev/null && pwd || true)"
  if [[ -n "$qt_base" ]]; then
    for d in "$qt_base/Tools"/mingw*_64/bin; do
      [[ -d "$d" ]] && mingw_candidates+=("$d")
    done
  fi
  for d in /d/software/QT/Tools/mingw*_64/bin /c/Qt/Tools/mingw*_64/bin; do
    [[ -d "$d" ]] && mingw_candidates+=("$d")
  done
  for c in "${mingw_candidates[@]}"; do
    p="$(norm_path "$c")"
    p="${p%/}"
    if [[ -f "$p/g++.exe" && -f "$p/mingw32-make.exe" ]]; then
      MINGW_BIN="$p"
      break
    fi
  done
fi
if [[ -z "$MINGW_BIN" || ! -f "$MINGW_BIN/g++.exe" ]]; then
  echo "error: could not locate MinGW toolchain (g++.exe). Pass --mingw-bin <dir> or set MINGW_BIN." >&2
  exit 1
fi

# CMake
CMAKE_BIN=""
if [[ -n "$CMAKE_ARG" ]]; then
  CMAKE_BIN="$CMAKE_ARG"
else
  cmake_candidates=()
  [[ -n "${CMAKE:-}" ]] && cmake_candidates+=("$CMAKE")
  if command -v cmake >/dev/null 2>&1; then
    cmake_candidates+=("$(command -v cmake)")
  fi
  cached_cmake="$(cache_val CMAKE_COMMAND)"
  if [[ -n "$cached_cmake" ]]; then
    cmake_candidates+=("$(norm_path "$cached_cmake")")
  fi
  qt_base="$(cd "$QT_ROOT/../.." 2>/dev/null && pwd || true)"
  if [[ -n "$qt_base" ]]; then
    for d in "$qt_base/Tools"/CMake*/bin/cmake.exe; do
      [[ -f "$d" ]] && cmake_candidates+=("$d")
    done
  fi
  for d in /d/software/QT/Tools/CMake*/bin/cmake.exe /c/Qt/Tools/CMake*/bin/cmake.exe \
           "/c/Program Files/CMake/bin/cmake.exe"; do
    [[ -f "$d" ]] && cmake_candidates+=("$d")
  done
  for c in "${cmake_candidates[@]}"; do
    if [[ -f "$c" ]]; then
      CMAKE_BIN="$c"
      break
    fi
  done
fi
if [[ -z "$CMAKE_BIN" || ! -f "$CMAKE_BIN" ]]; then
  echo "error: could not locate cmake. Pass --cmake <path> or set CMAKE." >&2
  exit 1
fi

# Flutter (only needed for build/configure)
FLUTTER_BIN=""
if [[ -n "$FLUTTER_ARG" ]]; then
  FLUTTER_BIN="$FLUTTER_ARG"
else
  flutter_candidates=()
  [[ -n "${FLUTTER_EXECUTABLE:-}" ]] && flutter_candidates+=("$FLUTTER_EXECUTABLE")
  cached_flutter="$(cache_val FLUTTER_EXECUTABLE)"
  if [[ -n "$cached_flutter" ]]; then
    flutter_candidates+=("$(norm_path "$cached_flutter")")
  fi
  if command -v flutter >/dev/null 2>&1; then
    flutter_candidates+=("$(command -v flutter)")
  fi
  for d in /d/software/flutter*/flutter/bin/flutter /c/flutter/bin/flutter \
           "$HOME/flutter/bin/flutter" "$ROOT/../flutter/bin/flutter"; do
    [[ -f "$d" ]] && flutter_candidates+=("$d")
  done
  for c in "${flutter_candidates[@]}"; do
    if [[ -f "$c" ]]; then
      FLUTTER_BIN="$c"
      break
    fi
  done
fi
if [[ $RUN_BUILD -eq 1 && -z "$FLUTTER_BIN" ]]; then
  echo "error: could not locate flutter. Pass --flutter <path> or set FLUTTER_EXECUTABLE." >&2
  exit 1
fi

export PATH="$MINGW_BIN:$QT_ROOT/bin:$(dirname "$CMAKE_BIN"):$PATH"

echo "[package] root:      $ROOT"
echo "[package] config:    $CONFIG"
echo "[package] build dir: $BUILD_DIR"
echo "[package] Qt:        $QT_ROOT"
echo "[package] MinGW:     $MINGW_BIN"
echo "[package] CMake:     $CMAKE_BIN"
echo "[package] Flutter:   ${FLUTTER_BIN:-<skipped>}"
echo "[package] jobs:      $JOBS"

# --- Build --------------------------------------------------------------------

if [[ $RUN_BUILD -eq 1 ]]; then
  if [[ ! -f "$ROOT/flutter_app/.dart_tool/package_config.json" ]]; then
    echo "[package] Fetching Dart dependencies (flutter pub get)..."
    (cd "$ROOT/flutter_app" && "$FLUTTER_BIN" pub get)
  fi

  if [[ ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
    echo "[package] Configuring CMake ($CONFIG)..."
    mkdir -p "$BUILD_DIR"
    "$CMAKE_BIN" -S "$ROOT" -B "$BUILD_DIR" -G "MinGW Makefiles" \
      -DCMAKE_BUILD_TYPE="$CONFIG" \
      -DCMAKE_PREFIX_PATH="$(to_win "$QT_ROOT")" \
      -DFLUTTER_EXECUTABLE="$(to_win "$FLUTTER_BIN")"
  else
    cached_flutter="$(cache_val FLUTTER_EXECUTABLE)"
    if [[ -z "$cached_flutter" || ! -f "$(norm_path "$cached_flutter")" ]]; then
      "$CMAKE_BIN" -S "$ROOT" -B "$BUILD_DIR" \
        -DFLUTTER_EXECUTABLE="$(to_win "$FLUTTER_BIN")"
    fi
  fi

  echo "[package] Building all targets..."
  "$CMAKE_BIN" --build "$BUILD_DIR" --parallel "$JOBS"
else
  echo "[package] Skipping build (--skip-build)"
fi

# --- Tests --------------------------------------------------------------------

if [[ $RUN_TESTS -eq 1 ]]; then
  CTEST_BIN="$(dirname "$CMAKE_BIN")/ctest.exe"
  if [[ ! -f "$CTEST_BIN" ]]; then
    CTEST_BIN="$(command -v ctest 2>/dev/null || true)"
  fi
  if [[ -n "$CTEST_BIN" && -f "$BUILD_DIR/CTestTestfile.cmake" ]]; then
    echo "[package] Running ctest..."
    "$CTEST_BIN" --test-dir "$BUILD_DIR" --output-on-failure
  else
    echo "[package] ctest or test suite not found; skipping tests" >&2
  fi
fi

# --- Stage --------------------------------------------------------------------

EXE="$BUILD_DIR/QFlutter.exe"
if [[ ! -f "$EXE" ]]; then
  echo "error: $EXE not found. Build first or drop --skip-build." >&2
  exit 1
fi
if [[ ! -d "$BUILD_DIR/flutter_assets" ]]; then
  echo "error: $BUILD_DIR/flutter_assets not found. Build first or drop --skip-build." >&2
  exit 1
fi

OUT_DIR="$DIST_ROOT/$PKG_NAME"
if [[ -z "$DIST_ROOT" || "$DIST_ROOT" == "/" || -z "$PKG_NAME" ]]; then
  echo "error: refusing to stage into unsafe path: $OUT_DIR" >&2
  exit 1
fi

echo "[package] Staging $OUT_DIR"
mkdir -p "$DIST_ROOT"
rm -rf -- "$OUT_DIR"
mkdir -p "$OUT_DIR"

# Host executable + Flutter embedder runtime (also copied by CMake POST_BUILD).
for f in QFlutter.exe flutter_engine.dll icudtl.dat WebView2Loader.dll; do
  if [[ -f "$BUILD_DIR/$f" ]]; then
    cp -f "$BUILD_DIR/$f" "$OUT_DIR/$f"
  fi
done

# Qt runtime: DLLs, platform/multimedia plugins, FFmpeg DLLs and compiler runtime.
echo "[package] Running windeployqt..."
"$QT_ROOT/bin/windeployqt.exe" \
  --no-translations \
  --no-system-d3d-compiler \
  --no-system-dxc-compiler \
  --no-opengl-sw \
  --compiler-runtime \
  --dir "$OUT_DIR" \
  "$OUT_DIR/QFlutter.exe"

# Safety net: copy core runtime files if windeployqt skipped any of them.
for f in Qt6Core.dll Qt6Gui.dll Qt6Multimedia.dll Qt6Network.dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll; do
  if [[ ! -f "$OUT_DIR/$f" && -f "$QT_ROOT/bin/$f" ]]; then
    cp -f "$QT_ROOT/bin/$f" "$OUT_DIR/$f"
  fi
done
for pattern in 'avcodec-*.dll' 'avformat-*.dll' 'avutil-*.dll' 'swresample-*.dll' 'swscale-*.dll'; do
  for src in "$QT_ROOT"/bin/$pattern; do
    if [[ -f "$src" ]]; then
      cp -f "$src" "$OUT_DIR/$(basename "$src")"
    fi
  done
done

# Flutter Dart bundle (JIT kernel_blob + assets) synced by the CMake build.
rm -rf -- "$OUT_DIR/flutter_assets"
mkdir -p "$OUT_DIR/flutter_assets"
cp -R "$BUILD_DIR/flutter_assets/." "$OUT_DIR/flutter_assets/"

# Optional AOT bundle (only usable with an AOT-enabled flutter_engine.dll).
if [[ $INCLUDE_AOT -eq 1 ]]; then
  if [[ -d "$BUILD_DIR/flutter_aot" && -f "$BUILD_DIR/flutter_aot/app.so" ]]; then
    rm -rf -- "$OUT_DIR/flutter_aot"
    mkdir -p "$OUT_DIR/flutter_aot"
    cp -R "$BUILD_DIR/flutter_aot/." "$OUT_DIR/flutter_aot/"
  else
    echo "[package] warning: --with-aot requested but $BUILD_DIR/flutter_aot/app.so not found" >&2
  fi
fi

# --- Verify staged package ----------------------------------------------------

missing=()
for f in \
  QFlutter.exe \
  flutter_engine.dll \
  icudtl.dat \
  WebView2Loader.dll \
  platforms/qwindows.dll \
  multimedia/ffmpegmediaplugin.dll \
  Qt6Core.dll \
  Qt6Gui.dll \
  Qt6Multimedia.dll \
  Qt6Network.dll \
  libgcc_s_seh-1.dll \
  libstdc++-6.dll \
  libwinpthread-1.dll \
  flutter_assets/kernel_blob.bin; do
  [[ -f "$OUT_DIR/$f" ]] || missing+=("$f")
done
for prefix in avcodec avformat avutil swresample swscale; do
  found=0
  for f in "$OUT_DIR/$prefix"-*.dll; do
    [[ -f "$f" ]] && found=1 && break
  done
  [[ $found -eq 1 ]] || missing+=("$prefix-*.dll")
done
if [[ ${#missing[@]} -gt 0 ]]; then
  echo "error: staged package is missing required files:" >&2
  printf '  - %s\n' "${missing[@]}" >&2
  exit 1
fi

# --- Zip ----------------------------------------------------------------------

if [[ $MAKE_ZIP -eq 1 ]]; then
  ZIP="$DIST_ROOT/$PKG_NAME.zip"
  rm -f -- "$ZIP"
  echo "[package] Creating $ZIP"
  (cd "$DIST_ROOT" && "$CMAKE_BIN" -E tar cf "$PKG_NAME.zip" --format=zip "$PKG_NAME")
fi

echo "[package] Done."
echo "  folder: $OUT_DIR ($(du -sh "$OUT_DIR" | cut -f1))"
if [[ $MAKE_ZIP -eq 1 ]]; then
  echo "  zip:    $DIST_ROOT/$PKG_NAME.zip ($(du -sh "$DIST_ROOT/$PKG_NAME.zip" | cut -f1))"
fi
