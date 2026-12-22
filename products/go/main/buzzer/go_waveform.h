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

  Player(const int8_t *data, const Note &note)
      : pcm(data), size(duration(note.recording) * samples_per_ms),
        output(note.duration_ms * samples_per_ms), pitch(note.pitch_percent),
        intensity(note.intensity) {}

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
