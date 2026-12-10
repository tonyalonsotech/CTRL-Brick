// CTRL Wave: the values the waveform code needs from the plugin's parameters (src/engine/params.def holds the parameters
// themselves; src/engine/plugin.c turns them into these through wave_bridge.h).
#pragma once

namespace ctbk {

// CHANNEL's options, in params.def's order ("L|Mono|R|Stereo"): Stereo = the L lane above the R lane
enum Channel : int { CH_Left = 0, CH_Mono, CH_Right, CH_Stereo, kNumChannels };

constexpr int kNumTimes = 7;                 // TIME: beats across the screen
constexpr int kTimeBeats[kNumTimes] = {4, 8, 16, 32, 64, 128, 256};
constexpr float kLowCrossover = 250.f, kHighCrossover = 2500.f;   // the colour bands: red below, green between, blue above
constexpr double kDefaultTempo = 120.0;      // when the host gives no tempo

}  // namespace ctbk
