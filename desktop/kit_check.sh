#!/usr/bin/env bash
# LOCAL ONLY (PluginTemplate/desktop). The Mac kit, checked here before it is packed (no Mac compiler on this machine): inside a
# Linux container, in the kit folder, the kit's own files are built the way build_mac.sh builds them, with the macOS folder
# lookup (CTRL_DLADDR_TEST: dladdr, out of a .vst bundle / into a .vst3's Contents/Resources), in bundle-shaped folders:
# the VST2 loads and passes the rate test; the VST3 compiles and links (no editor) and its folder lookup finds Resources/.
set -euo pipefail
. ./kit.env
CF="-O2 -std=gnu11 -fPIC -w -DCTRL_DLADDR_TEST -Iwrapper -Ibuild $CFLAGS"
T=/tmp/k; rm -rf $T; mkdir -p "$T/F/$NAME.vst/Contents/MacOS" "$T/$NAME.vst3/Contents/MacOS" "$T/$NAME.vst3/Contents/Resources"
cp -R "mpc/$FN/." "$T/F/"
gcc $CF -DVSTPluginMain=ctrl_inner_main -c wrapper/vst2_wrap.c -o $T/vst2_wrap.o
# shellcheck disable=SC2086
gcc $CF -shared $SOURCES desktop/vst2_rate.c desktop/mac_compat.c $T/vst2_wrap.o $LIBS -lpthread -ldl -o "$T/F/$NAME.vst/Contents/MacOS/$NAME"
if [ "${VST3:-0}" = 1 ]; then
# shellcheck disable=SC2086
gcc $CF -shared -DMPC_DESKTOP=1 $SOURCES wrapper/vst3_wrap.c desktop/vst3_mac.c $LIBS -lpthread -ldl -Wl,--no-undefined \
  -o "$T/$NAME.vst3/Contents/MacOS/$NAME"
nm -D --defined-only "$T/$NAME.vst3/Contents/MacOS/$NAME" | grep -q " T bundleEntry$" && echo "ok   the VST3 links, with bundleEntry"
fi
gcc -O2 -w desktop/vst2_test.c -ldl -lm -o $T/vst2_test
gcc -O2 -w desktop/rate_test.c -ldl -lm -o $T/rate_test
$T/vst2_test "$T/F/$NAME.vst/Contents/MacOS/$NAME" "$NPARAMS" "$NAME"
$T/rate_test "$T/F/$NAME.vst/Contents/MacOS/$NAME" "$KIND"
