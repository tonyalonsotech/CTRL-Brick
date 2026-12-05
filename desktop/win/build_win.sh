#!/usr/bin/env bash
# LOCAL ONLY (PluginTemplate/desktop). Runs inside the ctrl-desktop-win image (mingw-w64, static cairo/FreeType, Wine), in the
# plugin's folder, for build_desktop.sh. Builds and tests, for 64-bit Windows:
#   1. the MPC desktop software's VST2: <stage>/mpc/<Vendor> - VST - <Name>/<so>.dll (the MPC folder, the DLL in place of the .so)
#      = the platform's vst2_wrap.c behind vst2_rate.c (any host rate), rename() as on the MPC (win_compat.h: the SKIN menu);
#   2. the VST3 for DAWs: <stage>/vst3-win/<Name>.vst3 = the platform's vst3_wrap.c with the Windows editor (win/vst3_editor.c:
#      the MPC skin in the plugin window) and COM byte order (win/vst3_abi.h), the engine's files (wavetables/) beside the DLL;
#   3. under Wine: the VST2 loads (vst2_test), works at 44.1 to 192 kHz (rate_test), and the platform's VST3 host test.
# Args: <mpc-vst-plugins> <PluginTemplate/desktop> <stage dir> <MPC folder name> <fx|synth> [<1: the VST3 too>]
set -euo pipefail
MV="$1"; DT="$2"; ST="$3"; FN="$4"; KIND="$5"; VST3="${6:-0}"
eval "$(python3 "$MV/tools/gen_vst.py" vst.json --shell)"
T=x86_64-w64-mingw32
STEM="${SO%.so}"; F="$ST/mpc/$FN"; DLL="$F/$STEM.dll"
OBJ="build/desktop/obj-win"; rm -rf "$OBJ"; mkdir -p "$OBJ"   # relative (no spaces): the object lists below are word-split
FORCE="-include $DT/win/win_compat.h"

# ---- 1. VST2 for the MPC desktop software
CF="-O2 -g0 -w $FORCE"
O=""
for f in $SOURCES; do o="$OBJ/v2_${f//\//_}.o"; $T-gcc $CF -std=gnu11 $CFLAGS -I"$MV/wrapper" -Ibuild -c "$f" -o "$o"; O="$O $o"; done
$T-gcc $CF -std=gnu11 $CFLAGS -I"$MV/wrapper" -Ibuild -DVSTPluginMain=ctrl_inner_main -c "$MV/wrapper/vst2_wrap.c" -o "$OBJ/vst2_wrap.o"
$T-gcc $CF -std=gnu11 -I"$MV/wrapper" -c "$DT/vst2_rate.c" -o "$OBJ/vst2_rate.o"
$T-gcc -O2 -c "$DT/win/win_compat.c" -o "$OBJ/win_compat.o"
$T-gcc -shared $O "$OBJ/vst2_wrap.o" "$OBJ/vst2_rate.o" "$OBJ/win_compat.o" "$DT/win/vst2_exports.def" $LIBS -static -lpthread \
  -Wl,--exclude-libs,ALL -Wl,--no-undefined -o "$DLL"
$T-strip "$DLL"
python3 - "$F/plugin.json" "$STEM.dll" <<'PY'
import json, sys
p = sys.argv[1]; d = json.load(open(p)); d["file64"] = sys.argv[2]
open(p, "w").write(json.dumps(d, indent=2, ensure_ascii=False) + "\n")
PY
echo "VST2 exports: $($T-objdump -p "$DLL" | awk '/Ordinal\/Name Pointer/{f=1;next} f&&NF==0{f=0} f{print $NF}' | tr '\n' ' ')"

# ---- 2. VST3 for DAWs (only with build_desktop.sh --vst3: parked, 2026-12-01)
if [ "$VST3" = 1 ]; then
W="$OBJ/wrapper-win"; cp -r "$MV/wrapper" "$W"; cp "$DT/win/vst3_editor.c" "$DT/win/vst3_abi.h" "$W/"
PKG="cairo freetype2"
CF3="-O2 -g0 -w -DMPC_DESKTOP=1 -DVST3_EDITOR -DCAIRO_WIN32_STATIC_BUILD $FORCE $($T-pkg-config --cflags $PKG)"
B="$ST/vst3-win/$NAME.vst3"; rm -rf "$ST/vst3-win"; mkdir -p "$B/Contents/x86_64-win"
O3=""
for f in $SOURCES; do o="$OBJ/v3_${f//\//_}.o"; $T-gcc $CF3 -std=gnu11 $CFLAGS -I"$W" -Ibuild -c "$f" -o "$o"; O3="$O3 $o"; done
$T-gcc $CF3 -std=gnu11 $CFLAGS -I"$W" -Ibuild -c "$W/vst3_wrap.c" -o "$OBJ/vst3_wrap.o"
SL="$OBJ/staticlibs"; mkdir -p "$SL"   # static archives without their dllexport marks: the DLL exports only the entry points
for a in /usr/$T/sys-root/mingw/lib/lib{cairo,pixman-1,bz2,freetype,png16,z,fontconfig,expat,harfbuzz}.a; do
  [ -f "$a" ] && $T-objcopy --remove-section=.drectve "$a" "$SL/$(basename "$a")"
done
DLL3="$B/Contents/x86_64-win/$NAME.vst3"
$T-g++ -shared $O3 "$OBJ/vst3_wrap.o" "$OBJ/win_compat.o" $LIBS -static -L"$SL" $($T-pkg-config --static --libs $PKG) \
  -luser32 -lgdi32 -lole32 -lpthread -Wl,--exclude-libs,ALL -Wl,--no-undefined -o "$DLL3"
$T-strip "$DLL3"
for d in "$F"/*/; do   # the engine's own files (wavetables/ ...), not the MPC's skins and presets
  n="$(basename "$d")"; case "$n" in "Plugin Skins"|Presets) ;; *) cp -r "$d" "$B/Contents/x86_64-win/" ;; esac
done
python3 "$MV/tools/desktop_skin.py" "$F" "$B/Contents/Resources/skin" >/dev/null
cp "$MV"/tools/html_art/fonts/TitilliumWeb-{Regular,SemiBold,Bold}.ttf "$MV/tools/html_art/fonts/OFL.txt" "$B/Contents/Resources/skin/"
echo "VST3 exports: $($T-objdump -p "$DLL3" | awk '/Ordinal\/Name Pointer/{f=1;next} f&&NF==0{f=0} f{print $NF}' | tr '\n' ' ')"
fi

# ---- 3. tests under Wine
NP="$(awk '/#define NPARAMS /{print $3}' build/params.h)"
$T-gcc -O2 -w "$DT/vst2_test.c" -static -o "$OBJ/vst2_test.exe"
$T-gcc -O2 -w "$DT/rate_test.c" -static -o "$OBJ/rate_test.exe"
[ "$VST3" = 0 ] || $T-gcc -O1 -w -std=gnu11 -I"$W" "$MV/tools/vst3_host_test.c" -lm -static -o "$OBJ/vst3_host_test.exe"
export WINEPREFIX=/tmp/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree=;mshtml="
mkdir -p "$WINEPREFIX"; timeout 300 wine wineboot -i >/dev/null 2>&1 || true; timeout 120 wineserver -w || true
# each test writes a file and Wine is shut down after it: Wine's own processes would hold a pipe open for ever
wt() {   # <log> <seconds> <command...>
  local log="$1" t="$2"; shift 2
  timeout "$t" "$@" > "$OBJ/$log" 2>&1 || echo "(stopped or failed: exit $?)" >> "$OBJ/$log"
  timeout 30 wineserver -k >/dev/null 2>&1 || true
  tr -d '\r' < "$OBJ/$log"
}
echo "== Windows VST2: load"
wt vst2_test.log 300 wine "$OBJ/vst2_test.exe" "$DLL" "$NP" "$NAME"
echo "== Windows VST2: sample rates"
wt rate_test.log 600 wine "$OBJ/rate_test.exe" "$DLL" "$KIND"
[ "$VST3" = 0 ] || echo "== Windows VST3: the platform's host test (its editor checks expect the Linux X11 editor, its program checks two presets)"
[ "$VST3" = 0 ] || wt vst3_test.log 600 xvfb-run -a wine "$OBJ/vst3_host_test.exe" "Z:$DLL3" | grep -E "FAIL|failed|passed|stopped" | head -20 || true
