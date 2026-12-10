#!/usr/bin/env bash
# Host tests: the plugin through its real mpc_engine() interface (parameters, the "state" string MPC stores, the pictures' frames)
# and its sound (brick_dsp.c: Init untouched, the ceiling, distortion, loudness, clicks), and the generated files.
#   tests/run_tests.sh           sanitizer build (ASan + UBSan)
#   tests/run_tests.sh fast      -O2, no sanitizers (tools/build_device.sh runs this before every build)
#   tests/run_tests.sh overlay   the live waveform's overlay against a simulated MPC display (tests/test_overlay.cpp, ~25 s)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
OUT="${TMPDIR:-/tmp}/mpc-ctrl-brick-tests"; mkdir -p "$OUT"
UP="${MPC_VST_PLUGINS:-}"
[ -n "$UP" ] || { for c in "$ROOT/third_party/mpc-vst-plugins" "$ROOT/../mpc-vst-plugins"; do [ -f "$c/wrapper/engine.h" ] && UP="$c" && break; done; }
WRAP="$UP/wrapper"
[ -f "$WRAP/engine.h" ] || { echo "mpc-vst-plugins not found: set MPC_VST_PLUGINS=/path/to/mpc-vst-plugins" >&2; exit 2; }
MODE="${1:-san}"
case "$MODE" in
  fast|overlay) F="-O2" ;;
  *)    F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
esac
CF="-std=gnu11 -Wall -Wextra -Wno-unused-function -Werror $F"
# (1.2.1) the live waveform (src/live/, C++ as on the device: gnu++11); on a desktop it finds no MPC screen and stays idle
CXF="-std=gnu++11 -Wall -Wextra -Werror -Wno-missing-field-initializers $F"
objs=()
for f in "$ROOT"/src/live/*.cpp; do
  o="$OUT/live_$(basename "$f" .cpp).o"
  g++ $CXF -I"$ROOT/src/live" -c "$f" -o "$o"
  objs+=("$o")
done
gcc $CF -DBIG_SPLIT=$(sed -n "s/^#define BIG_SPLIT \([0-9]*\).*/\1/p" "$ROOT/src/engine/plugin.c") -I"$WRAP" -I"$ROOT/src/ctrl" -I"$ROOT/src/engine" -I"$ROOT/src/live" -c "$HERE/test_engine.c" -o "$OUT/t_test.o"
gcc $CF -I"$WRAP" -I"$ROOT/src/ctrl" -I"$ROOT/src/engine" -I"$ROOT/src/live" -c "$ROOT/src/engine/plugin.c" -o "$OUT/t_plugin.o"
gcc $CF -I"$WRAP" -I"$ROOT/src/ctrl" -I"$ROOT/src/engine" -c "$ROOT/src/engine/brick_dsp.c" -o "$OUT/t_dsp.o"
cobjs=()
for f in "$ROOT"/src/ctrl/*.c; do o="$OUT/t_$(basename "$f" .c).o"; gcc $CF -I"$WRAP" -I"$ROOT/src/ctrl" -c "$f" -o "$o"; cobjs+=("$o"); done
if [ "$MODE" = overlay ]; then
  g++ $CXF -I"$ROOT/src/live" -o "$OUT/test_overlay" "$HERE/test_overlay.cpp" "${objs[@]}" -ldl -lpthread
  "$OUT/test_overlay" "$OUT"
  echo "ALL OVERLAY TESTS PASSED"
  exit 0
fi
g++ $F -o "$OUT/test_engine" "$OUT/t_test.o" "$OUT/t_plugin.o" "$OUT/t_dsp.o" "${cobjs[@]}" "${objs[@]}" -lm -ldl -lpthread
"$OUT/test_engine"

if [ "$MODE" = san ] && command -v python3 >/dev/null && python3 -c "import PIL" 2>/dev/null; then
  echo "generated files"
  python3 "$ROOT/tools/gen_params.py" --check
  python3 "$ROOT/tools/gen_layout.py" --check
  python3 "$ROOT/tools/gen_brick_art.py" --check
  python3 "$ROOT/tools/gen_live.py" --check
  python3 "$ROOT/tools/brick_anim.py" --check-c "$ROOT/src/engine/plugin.c"
fi
echo "ALL HOST TESTS PASSED ($MODE)"
