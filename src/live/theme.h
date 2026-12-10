// CTRL Brick's live waveform: page geometry and colours (generated: live_geom.h, from tools/gen_layout.py by tools/gen_live.py).
#pragma once
#include <cstddef>
#include <cstdint>
#include "live_geom.h"

namespace ctbk {
// The MPC's still picture at a live-area point for an instance (the rainbow at its COLOR shade): what the overlay's probe accepts
// besides its own pictures. 0xffffffff while unknown. Defined in brick_live.cpp.
uint32_t liveStillPixel(int instance, int x, int y);
// The rainbow at full COLOR at a live-area point (0xffffffff outside): every COLOR shade lies on the line from kDark to it.
uint32_t liveBrightPixel(int x, int y);
// The cut-out for an instance (kGraphW x kGraphH, 1 = the overlay paints), following the frames the engine shows; nullptr = use the
// fixed one (live_mask.h, every frame cut out). Defined in brick_live.cpp; the buffers live as long as the library.
const uint8_t* liveMask(int instance);
// Changes whenever that cut-out is rebuilt.
uint32_t liveMaskGen(int instance);
// A line for the diagnose file about the client's own drawing (the BRICK knob's body). Defined in brick_live.cpp.
void liveDiagLine(char* buf, size_t n);
}  // namespace ctbk
