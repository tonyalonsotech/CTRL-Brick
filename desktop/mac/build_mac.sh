#!/usr/bin/env bash
# A CTRL plugin's macOS desktop builds (made by PluginTemplate/desktop/build_desktop.sh; local only). On the Mac, in this kit:
#   bash build_mac.sh
# Needs Apple's command line tools (xcode-select --install). Universal (Apple Silicon and Intel), signed ad hoc:
#   out/<base>-<ver>-MPC-Desktop-Mac.zip   the MPC desktop software's VST2: the plugin's MPC folder with <Name>.vst in it.
#       Install: the whole folder into /Library/Application Support/Akai/MPC 3/Synths/, that folder added as a Plugins folder
#       in the software's Preferences (once), then a plugin scan (the user's test with CTRL MixBus, 2026-12-01).
#   out/<base>-<ver>-VST3-Mac.zip          (a kit made with build_desktop.sh --vst3 only) the VST3 for DAWs: <Name>.vst3, into ~/Library/Audio/Plug-Ins/VST3/. On the Mac a DAW
#       shows its own parameter view: the MPC-skin window is drawn for Linux and Windows only.
# Then loads the VST2 and checks it at 44.1 to 192 kHz.
set -euo pipefail
cd "$(dirname "$0")"
. ./kit.env   # BASE VER NAME STEM FN KIND SOURCES CFLAGS LIBS NPARAMS VST3
VST3="${VST3:-0}"
ARCH="-arch arm64 -arch x86_64"
echo 'int main(void){return 0;}' > /tmp/ctrl_arch_probe.c
if ! clang $ARCH /tmp/ctrl_arch_probe.c -o /tmp/ctrl_arch_probe 2>/dev/null; then ARCH=""; echo "(no universal build here: this Mac's CPU only)"; fi
# the wrapper's optional engine hooks (engine.h, weak): absent from most engines, so allowed to stay unresolved (0 at load)
WEAK="-Wl,-U,_mpc_engine_changed -Wl,-U,_mpc_engine_sample_draw"
CF="-O2 -std=gnu11 -mmacosx-version-min=10.13 -w -include desktop/mac_force.h -Iwrapper -Ibuild $CFLAGS"
OUT=out; rm -rf "$OUT" obj; mkdir -p "$OUT" obj
plist() {   # <bundle> <executable> <id>
  cat > "$1/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleDevelopmentRegion</key><string>English</string>
  <key>CFBundleExecutable</key><string>$2</string>
  <key>CFBundleIdentifier</key><string>$3</string>
  <key>CFBundleName</key><string>$2</string>
  <key>CFBundlePackageType</key><string>BNDL</string>
  <key>CFBundleSignature</key><string>????</string>
  <key>CFBundleShortVersionString</key><string>$VER</string>
  <key>CFBundleVersion</key><string>$VER</string>
</dict></plist>
PLIST
  printf 'BNDL????' > "$1/Contents/PkgInfo"
}
ID="tech.ctrl.$(echo "$STEM" | tr -cd 'a-z0-9')"

# ---- the MPC desktop software's VST2
F="$OUT/MPC Desktop/$FN"; B="$F/$NAME.vst"
mkdir -p "$B/Contents/MacOS"; cp -R "mpc/$FN/." "$F/"
clang $ARCH $CF -DVSTPluginMain=ctrl_inner_main -c wrapper/vst2_wrap.c -o obj/vst2_wrap.o
# shellcheck disable=SC2086
clang $ARCH $CF $SOURCES desktop/vst2_rate.c desktop/mac_compat.c obj/vst2_wrap.o -bundle \
  -exported_symbols_list desktop/vst2_exports.txt $WEAK $LIBS -o "$B/Contents/MacOS/$NAME"
plist "$B" "$NAME" "$ID.vst2"
python3 - "$F/plugin.json" "$NAME.vst" <<'PY'
import json, sys
p = sys.argv[1]; d = json.load(open(p)); d["file64"] = sys.argv[2]
open(p, "w").write(json.dumps(d, indent=2, ensure_ascii=False) + "\n")
PY
codesign --force -s - "$B"
echo "VST2: $(lipo -archs "$B/Contents/MacOS/$NAME"); exports $(nm -gU "$B/Contents/MacOS/$NAME" | awk '{print $3}' | tr '\n' ' ')"

# ---- the VST3 for DAWs (no editor on macOS; parked 2026-12-01, a --vst3 kit only)
if [ "$VST3" = 1 ]; then
B3="$OUT/VST3/$NAME.vst3"; mkdir -p "$B3/Contents/MacOS" "$B3/Contents/Resources"
# shellcheck disable=SC2086
clang $ARCH $CF -DMPC_DESKTOP=1 $SOURCES wrapper/vst3_wrap.c desktop/vst3_mac.c -bundle \
  -exported_symbols_list desktop/vst3_exports.txt $WEAK $LIBS -o "$B3/Contents/MacOS/$NAME"
for d in "mpc/$FN"/*/; do   # the engine's own files (wavetables/ ...) in Resources, where the plugin looks (wrapper/plugin_dir.h)
  n="$(basename "$d")"; case "$n" in "Plugin Skins"|Presets) ;; *) cp -R "$d" "$B3/Contents/Resources/" ;; esac
done
plist "$B3" "$NAME" "$ID.vst3"
codesign --force -s - "$B3"
echo "VST3: $(lipo -archs "$B3/Contents/MacOS/$NAME"); exports $(nm -gU "$B3/Contents/MacOS/$NAME" | awk '{print $3}' | tr '\n' ' ')"
fi

# ---- checks: the VST2 loads, and works at 44.1 to 192 kHz
clang -O2 -w desktop/vst2_test.c -o obj/vst2_test
clang -O2 -w desktop/rate_test.c -o obj/rate_test
obj/vst2_test "$B/Contents/MacOS/$NAME" "$NPARAMS" "$NAME"
obj/rate_test "$B/Contents/MacOS/$NAME" "$KIND"

(cd "$OUT/MPC Desktop" && ditto -c -k --keepParent "$FN" "../$BASE-$VER-MPC-Desktop-Mac.zip")
[ "$VST3" = 0 ] || (cd "$OUT/VST3" && ditto -c -k --keepParent "$NAME.vst3" "../$BASE-$VER-VST3-Mac.zip")
echo; echo "done:"; ls -1 "$OUT"/*.zip
