#pragma once
#include "go_buzzer_types.h"
#include <algorithm>

namespace waveform {
constexpr uint32_t samples_per_ms = 12;
constexpr uint32_t duration(Recording id) {
  return id == Recording::Cough    ? 860
         : id == Recording::Sneeze ? 700
         : id == Recording::Geiger ? 40
         : id == Recording::Gasp   ? 440
                                   : 0;
}

// Overlap two 40 ms triangular windows. Their centers follow the duration
// slider while the rate within each window follows the pitch slider.
struct Player {
  const int8_t *pcm;
  int32_t size;
  int32_t output;
  int32_t pitch;
  int32_t intensity;
  Playback playback;

  Player(const int8_t *data, const Note &note)
      : pcm(data), size(duration(note.recording) * samples_per_ms),
        output(note.duration_ms * samples_per_ms), pitch(note.pitch_percent),
        intensity(note.intensity), playback(note.playback) {}

  // Fraction of the configured 50% duty ceiling, in 1/256 units.
  int drive(int frame) const {
    if (frame < 0 || frame >= output)
      return 0;
    if (playback == Playback::Resonant) {
      // Follow the peak of a 2 ms window with the hardware tone generator.
      int peak = 0;
      for (int i = 0; i < 24 && frame + i < output; i++) {
        int x = sample(frame + i);
        peak = std::max(peak, x < 0 ? -x : x);
      }
      return peak * 2;
    }
    int ramp = std::min<int>({frame, output - 1 - frame, 24});
    if (playback == Playback::OneBit) {
      // Gate the ultrasonic carrier by sign, with a dead zone for quiet gaps.
      return sample(frame) > 1 ? 256 * intensity * ramp / 2400 : 0;
    }
    return 128 * ramp / 24 + sample(frame);
  }
  int sample(int frame) const {
    if (frame < 0 || frame >= output)
      return 0;
    constexpr int hop = 20 * samples_per_ms;
    int offset = frame % hop;
    auto read = [&](int delta) {
      int center = frame - delta;
      int index = center * size / output + delta * pitch / 100;
      return index >= 0 && index < size ? int(pcm[index]) : 0;
    };
    int mixed = (read(offset) * (hop - offset) + read(offset - hop) * offset) / hop;
    // Short ramp avoids a step in coil current at either end.
    int ramp = std::min<int>({frame, output - 1 - frame, 24});
    return mixed * intensity * ramp / 2400;
  }
};
} // namespace waveform
