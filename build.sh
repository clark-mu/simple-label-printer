#!/usr/bin/env bash
set -euo pipefail
ROOT="$(CDPATH='' cd -- "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
BUILD="$ROOT/build"
DIST="$ROOT/dist"
MINGW_PREFIX="${MINGW_PREFIX:-/home/ubuntu/toolchains/linux-mingw/usr}"
CXX_NATIVE="${CXX_NATIVE:-g++}"
CXX32="${CXX32:-$MINGW_PREFIX/bin/i686-w64-mingw32-g++-win32}"
WINDRES="${WINDRES:-$MINGW_PREFIX/bin/i686-w64-mingw32-windres}"
OBJDUMP="${OBJDUMP:-$MINGW_PREFIX/bin/i686-w64-mingw32-objdump}"

build_tests() {
    local sources=(tests/run_tests.cpp)
    for f in tests/test_*.cpp; do sources+=("$f"); done
    for f in src/text_util.cpp src/presets.cpp src/label_doc.cpp src/label_doc_json.cpp src/label_layout.cpp src/ean13.cpp src/print_config.cpp src/i18n.cpp src/app_settings.cpp; do
        [ -f "$f" ] && sources+=("$f")
    done
    local extra=()
    [ -f third_party/cJSON/cJSON.c ] && extra+=(third_party/cJSON/cJSON.c)
    mkdir -p "$BUILD"
    "$CXX_NATIVE" -std=c++17 -O2 -Wall -Wextra -pthread -Isrc -Itests -Ithird_party/cJSON \
        "${sources[@]}" "${extra[@]}" -o "$BUILD/tests"
    "$BUILD/tests"
}

build_win() {
    for tool in "$CXX32" "$WINDRES" "$OBJDUMP"; do
        [ -x "$tool" ] || { echo "missing tool: $tool (set MINGW_PREFIX)" >&2; exit 2; }
    done
    mkdir -p "$BUILD" "$DIST"
    "$WINDRES" --include-dir=res --include-dir="$MINGW_PREFIX/i686-w64-mingw32/include" \
        -D_WIN32 -DUNICODE -D_UNICODE -O coff res/app.rc "$BUILD/resources.o"
    local lang_rc="$BUILD/lang_res.rc"
    {
        echo '#include <windows.h>'
        echo '#include "resource.h"'
        printf 'IDR_LANG_EN RCDATA "%s"\n' "$ROOT/lang/en.json"
        printf 'IDR_LANG_ZH_CN RCDATA "%s"\n' "$ROOT/lang/zh-CN.json"
    } > "$lang_rc"
    "$WINDRES" --include-dir=src --include-dir="$MINGW_PREFIX/i686-w64-mingw32/include" \
        -D_WIN32 -DUNICODE -D_UNICODE -O coff "$lang_rc" "$BUILD/lang_resources.o"
    local sources=(src/*.cpp third_party/cJSON/cJSON.c)
    "$CXX32" -std=c++17 -O2 -Wall -Wextra -fno-threadsafe-statics \
        -DUNICODE -D_UNICODE -DWINVER=0x0601 -D_WIN32_WINNT=0x0601 \
        -finput-charset=UTF-8 -Isrc -Ithird_party/cJSON \
        "${sources[@]}" "$BUILD/resources.o" "$BUILD/lang_resources.o" \
        -o "$DIST/SimpleLabel.exe" -mwindows \
        -static -static-libgcc -static-libstdc++ -Wl,-Map="$BUILD/link.map" \
        -lcomctl32 -lcomdlg32 -lgdi32 -limm32 -lshell32 -luser32 -lwinspool
    OBJDUMP="$OBJDUMP" ./tools/check-win7-imports.sh "$DIST/SimpleLabel.exe"
    [ -f "$DIST/presets.json" ] || cp data/presets.json "$DIST/presets.json"
    mkdir -p "$DIST/lang"
    cp "$ROOT/lang/"*.json "$DIST/lang/"
}

case "${1:-all}" in
    test) build_tests ;;
    win) build_win ;;
    all) build_tests; build_win ;;
    clean) rm -rf "$BUILD" ;;
    *) echo "usage: $0 test|win|all|clean" >&2; exit 2 ;;
esac
