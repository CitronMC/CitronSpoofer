#!/usr/bin/env bash
# Citron Spoofer: standalone build (MinGW-w64, C++20).
#   ./build_mingw.sh         build -> build/CitronSpoofer.exe
#   ./build_mingw.sh run     build + launch
#   ./build_mingw.sh clean   remove build/
#   ./build_mingw.sh tests   build + run the update manifest tests
set -e
cd "$(dirname "$0")"

MODE="${1:-}"
CXX=${CXX:-g++}
WINDRES=${WINDRES:-windres}
OBJ="${SPOOF_OBJ:-build/obj}"
OUT="${SPOOF_OUT:-build/CitronSpoofer.exe}"
IMGUI="third_party/imgui"

if [ "$MODE" = "clean" ]; then rm -rf build; echo "cleaned"; exit 0; fi

if [ "$MODE" = "tests" ]; then
  mkdir -p build
  "$CXX" -std=c++20 -O2 -Wall -Iinclude tools/update_manifest_tests.cpp -o build/update_manifest_tests.exe
  ./build/update_manifest_tests.exe
  exit $?
fi

mkdir -p "$OBJ" "$(dirname "$OUT")"

INCLUDES="-I$IMGUI -I$IMGUI/backends -Iinclude"
LTO="-flto"
[ "${SPOOF_LTO:-1}" = "0" ] && LTO="" && echo "*** LTO disabled ***"

# SPOOF_OFFICIAL=1 is for the citron.lol release only: it turns auto update on by default and marks
# the exe so tools/publish.py accepts it. Builds without it start with auto update off.
OFFICIAL=""
[ "${SPOOF_OFFICIAL:-0}" = "1" ] && OFFICIAL="-DCITRON_OFFICIAL_BUILD" && echo "*** official build ***"

CXXFLAGS="-std=c++20 -O2 $LTO $OFFICIAL -ffunction-sections -fdata-sections -fstack-protector-strong -DNDEBUG -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -pthread $INCLUDES -Wall -Wno-unknown-pragmas"
LDFLAGS="-mwindows -static -static-libgcc -static-libstdc++ -pthread $LTO -Wl,--gc-sections -Wl,--dynamicbase -Wl,--high-entropy-va -Wl,--nxcompat"
LIBS="-ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lgdi32 -luser32 -lole32 -limm32 -lshell32 -lversion -ladvapi32 -lwinhttp -lbcrypt"

IMGUI_SRC="$IMGUI/imgui.cpp $IMGUI/imgui_draw.cpp $IMGUI/imgui_tables.cpp $IMGUI/imgui_widgets.cpp \
$IMGUI/backends/imgui_impl_win32.cpp $IMGUI/backends/imgui_impl_dx11.cpp"

APP_SRC="src/main.cpp src/platform_win32_dx11.cpp src/theme.cpp src/widgets.cpp src/model.cpp \
src/logo.cpp src/app.cpp src/spoofer.cpp src/updater.cpp"

set +e
OBJS=""; FAIL=0
for source in $IMGUI_SRC $APP_SRC; do
  object="$OBJ/$(echo "$source" | sed 's#[/.]#_#g').o"
  echo "  CXX $source"
  if "$CXX" $CXXFLAGS -c "$source" -o "$object"; then OBJS="$OBJS $object"; else echo "  *** FAILED: $source"; FAIL=1; fi
done
set -e
[ "$FAIL" -ne 0 ] && echo "compile errors, aborting link" && exit 1

RES="$OBJ/citron_spoofer_res.o"
echo "  RC  citron.rc"
"$WINDRES" $OFFICIAL citron.rc -O coff --include-dir include -o "$RES"
OBJS="$OBJS $RES"

echo "  LINK $OUT"
"$CXX" $OBJS -o "$OUT" $LDFLAGS $LIBS
mkdir -p "$(dirname "$OUT")/assets/fonts"
cp -f assets/fonts/*.ttf assets/fonts/*.txt "$(dirname "$OUT")/assets/fonts/" 2>/dev/null || true
cp -f README.md "$(dirname "$OUT")/README.md"
echo "built -> $OUT"

[ "$MODE" = "run" ] && ( cd "$(dirname "$OUT")" && ./"$(basename "$OUT")" )
exit 0
