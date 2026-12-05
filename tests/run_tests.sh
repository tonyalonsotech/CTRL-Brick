#!/usr/bin/env bash
# Host tests: the plugin through its real mpc_engine() interface (parameters, the "state" string MPC stores, the pictures' frames)
# and its sound (brick_dsp.c: Init untouched, the ceiling, distortion, loudness, clicks), and the generated files.
#   tests/run_tests.sh           sanitizer build (ASan + UBSan)
#   tests/run_tests.sh fast      -O2, no sanitizers (tools/build_device.sh runs this before every build)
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
  fast) F="-O2" ;;
  *)    F="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" ;;
esac
CF="-std=gnu11 -Wall -Wextra -Wno-unused-function -Werror $F"
gcc $CF -I"$WRAP" -I"$ROOT/src/ctrl" -I"$ROOT/src/engine" -o "$OUT/test_engine" "$HERE/test_engine.c" "$ROOT/src/engine/plugin.c" "$ROOT/src/engine/brick_dsp.c" "$ROOT"/src/ctrl/*.c -lm
"$OUT/test_engine"

if [ "$MODE" = san ] && command -v python3 >/dev/null && python3 -c "import PIL" 2>/dev/null; then
  echo "generated files"
  python3 "$ROOT/tools/gen_params.py" --check
  python3 "$ROOT/tools/gen_layout.py" --check
  python3 "$ROOT/tools/gen_brick_art.py" --check
  python3 "$ROOT/tools/brick_anim.py" --check-c "$ROOT/src/engine/plugin.c"
fi
echo "ALL HOST TESTS PASSED ($MODE)"
