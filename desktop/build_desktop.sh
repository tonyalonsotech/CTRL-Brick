#!/usr/bin/env bash
# LOCAL ONLY (PluginTemplate/desktop; never committed, the user's rule: desktop builds stay local, 2026-12-01). Every desktop
# build of one CTRL plugin, from its newest MPC release (dist/*-Gen2.zip: the same version, skins and Q-Link map):
#   PluginTemplate/desktop/build_desktop.sh "<plugin folder>" [--vst3]   e.g. "CTRL Giant"
# The user's focus (2026-12-01): the MPC standalone and the MPC desktop software. VST3 for other DAWs is parked (their window had
# no UI and the page tabs were bunched at the top); --vst3 still builds it, the presets converter with it.
# Writes "<plugin>/build/desktop/out/" and copies it to "Desktop Builds/<base>-<ver>/" (next to the plugin folders):
#   <base>-<ver>-MPC-Desktop-Windows-x64.zip  the MPC desktop software's VST2: the plugin's MPC folder, a DLL in place of the .so
#                                            -> C:\ProgramData\Akai\MPC 3\Synths\, that folder added as a Plugins folder in
#                                               the software's Preferences (once), then a plugin scan
#   with --vst3:
#   <base>-<ver>-VST3-Windows-x64.zip         VST3 for DAWs, the MPC skin as its window -> C:\Program Files\Common Files\VST3\
#   <base>-<ver>-VST3-Linux-x64.zip           VST3 for DAWs, the MPC skin as its window -> ~/.vst3/
#   <base>-<ver>-Mac-kit.tar.gz               (always) on the Mac: bash build_mac.sh -> the MPC desktop software's VST2 for macOS
#                                            (and the VST3, without the window, from a --vst3 kit)
#   <base>-<ver>-VST3-Presets.zip             the plugin's MPC presets (.xpl) as VST3 presets, Windows and macOS/Linux, and
#                                            xpl2vstpreset.py for any preset saved on the MPC
# Any host rate: the engines run at 44.1 kHz as on the MPC; the VST3 converts in the platform's wrapper, the VST2 in
# vst2_rate.c (rate_test.c checks both builds at 22.05 to 192 kHz). Presets saved on the MPC load as they are in the VST2 (the
# same state) and through xpl2vstpreset.py in the VST3. Needs Docker. Images: docker/linux (Ubuntu 24.04), docker/win (mingw).
set -euo pipefail
DT="$(cd "$(dirname "$0")" && pwd)"
MPCDIR="$(cd "$DT/../.." && pwd)"
P="$(cd "${1:?usage: build_desktop.sh <plugin folder> [--vst3]}" && pwd)"; cd "$P"
VST3=0; [ "${2:-}" = --vst3 ] && VST3=1
MV="$MPCDIR/mpc-vst-plugins"
U="$(id -u):$(id -g)"
ZIP="$(ls -t dist/*-Gen2.zip | head -1)"
BASE="$(basename "$ZIP" | sed 's/-[0-9][0-9.]*-Gen2\.zip$//')"; VER="$(basename "$ZIP" | sed 's/^.*-\([0-9][0-9.]*\)-Gen2\.zip$/\1/')"
eval "$(python3 "$MV/tools/gen_vst.py" vst.json --shell)"
JV="$(python3 -c "import json;print(json.load(open('vst.json'))['version'])")"
[ "$JV" = "$(python3 -c "a,b,c='$VER'.split('.');print(int(a)*1000+int(b)*100+int(c)*10)")" ] || \
  { echo "$ZIP is $VER but vst.json is $JV: build the MPC release first" >&2; exit 1; }
KIND="$(python3 -c "import json;print('fx' if json.load(open('vst.json')).get('effect') else 'synth')")"
for f in $SOURCES; do case "$f" in src/*) ;; *) echo "source outside src/: $f (the Mac kit copies src/ only)" >&2; exit 1 ;; esac; done
echo "== $NAME $VER ($KIND) from $ZIP"

ST="$P/build/desktop"; rm -rf "$ST"; mkdir -p "$ST/mpc" "$ST/out"
python3 -c "import zipfile,sys; zipfile.ZipFile(sys.argv[1]).extractall(sys.argv[2])" "$ZIP" "$ST/mpc"
FN="$(ls "$ST/mpc")"; rm -f "$ST/mpc/$FN/$SO"
python3 "$MV/tools/gen_vst.py" vst.json --params-h >/dev/null
NP="$(awk '/#define NPARAMS /{print $3}' build/params.h)"
docker build -q -t ctrl-desktop-linux "$DT/docker/linux" >/dev/null
docker build -q -t ctrl-desktop-win "$DT/docker/win" >/dev/null

# ---- Windows: the MPC desktop VST2 and the VST3 (and their tests under Wine)
docker run --rm --init -u "$U" -e HOME=/tmp -v "$P":"$P" -v "$MV":"$MV":ro -v "$DT":"$DT":ro -w "$P" ctrl-desktop-win \
  bash "$DT/win/build_win.sh" "$MV" "$DT" "$ST" "$FN" "$KIND" "$VST3" 2>&1 | grep -v "XDG_RUNTIME_DIR"
( cd "$ST/mpc" && zip -qr "$ST/out/$BASE-$VER-MPC-Desktop-Windows-x64.zip" "$FN" )
[ "$VST3" = 0 ] || ( cd "$ST/vst3-win" && zip -qr "$ST/out/$BASE-$VER-VST3-Windows-x64.zip" "$NAME.vst3" )

# ---- Linux: the VST3 (the platform's build, with the MPC skin from the release)
if [ "$VST3" = 1 ]; then
docker run --rm --init -u "$U" -e HOME=/tmp -e VST3_SKIN="$ST/mpc/$FN" -v "$P":"$P" -v "$MV":"$MV":ro -w "$P" ctrl-desktop-linux \
  bash -c "\"$MV/tools/build_vst3.sh\" vst.json >/dev/null && echo 'Linux VST3 built'"
L3="$P/build/vst3/$NAME.vst3"
for d in "$ST/mpc/$FN"/*/; do
  n="$(basename "$d")"; case "$n" in "Plugin Skins"|Presets) ;; *) cp -r "$d" "$L3/Contents/x86_64-linux/" ;; esac
done
( cd "$P/build/vst3" && zip -qr "$ST/out/$BASE-$VER-VST3-Linux-x64.zip" "$NAME.vst3" )
fi

# ---- the Mac kit (checked here first: kit_check.sh)
K="$ST/kit/$BASE-$VER-Mac-kit"; mkdir -p "$K/build" "$K/desktop" "$K/mpc"
cp -R src "$K/src"; cp build/params.h "$K/build/"
cp -R "$MV/wrapper" "$K/wrapper"; cp "$DT/mac/plugin_dir.h" "$K/wrapper/plugin_dir.h"
cp "$DT"/{vst2_rate.c,vst2_test.c,rate_test.c} "$DT"/mac/{mac_force.h,mac_compat.c,vst3_mac.c,vst2_exports.txt,vst3_exports.txt} "$K/desktop/"
cp "$DT/mac/build_mac.sh" "$K/"; cp -R "$ST/mpc/$FN" "$K/mpc/"
printf 'BASE=%q\nVER=%q\nNAME=%q\nSTEM=%q\nFN=%q\nKIND=%q\nSOURCES=%q\nCFLAGS=%q\nLIBS=%q\nNPARAMS=%q\nVST3=%q\n' \
  "$BASE" "$VER" "$NAME" "${SO%.so}" "$FN" "$KIND" "$SOURCES" "$CFLAGS" "$LIBS" "$NP" "$VST3" > "$K/kit.env"
echo "== the Mac kit, checked on Linux"
docker run --rm -u "$U" -e HOME=/tmp -v "$K":/k:ro -v "$DT":/dt:ro -w /k golang:1.26 bash /dt/kit_check.sh
( cd "$ST/kit" && tar czf "$ST/out/$BASE-$VER-Mac-kit.tar.gz" "$BASE-$VER-Mac-kit" )

# ---- VST3 presets from the plugin's MPC presets
if [ "$VST3" = 1 ]; then
PR="$ST/presets/$BASE-$VER-VST3-Presets"; mkdir -p "$PR"
SRC=(); [ -d presets ] && SRC+=(presets); [ -d "$ST/mpc/$FN/Presets" ] && SRC+=("$ST/mpc/$FN/Presets")
if [ ${#SRC[@]} -gt 0 ]; then
  python3 "$DT/xpl2vstpreset.py" --windows "${SRC[@]}" -o "$PR/Windows" | grep -c -- "->" | sed 's/^/presets converted (Windows): /' || true
  python3 "$DT/xpl2vstpreset.py" --mac-linux "${SRC[@]}" -o "$PR/macOS and Linux" | grep -c -- "->" | sed 's/^/presets converted (macOS, Linux): /' || true
fi
cp "$DT/xpl2vstpreset.py" "$PR/"
( cd "$ST/presets" && zip -qr "$ST/out/$BASE-$VER-VST3-Presets.zip" "$BASE-$VER-VST3-Presets" )
fi

D="$MPCDIR/Desktop Builds/$BASE-$VER"; rm -rf "$D"; mkdir -p "$D"; cp "$ST/out/"* "$D/"
echo "== done: $D"; ls -1sh "$D"
