#pragma once
#include "buzzer/go_waveform.h"
#include "rgb.h"
#include <algorithm>
#include <array>

namespace reactions {
enum Mode : uint8_t { Off, Smoke, Fragrances, Geiger, Co2 };
enum Field : uint8_t {
  Voice,
  Length,
  Pitch,
  Rate,
  Intensity,
  Effect,
  Color,
  Brightness,
  Speed,
  Source,
  Count
};
constexpr uint8_t sizes[] = {6, 5, 5, 5, 5, 4, 5, 5, 5, 4};
using Profile = std::array<uint8_t, Count>;
enum RangeId : uint8_t {
  SmokePm,
  FragranceVoc,
  Co2Ppm,
  GeigerPm,
  GeigerVoc,
  GeigerCo2,
  RangeCount
};
inline int step(int id) { return id == Co2Ppm || id == GeigerCo2 ? 25 : 1; }
inline int maximum(int id) { return step(id) == 25 ? 10000 : 500; }
struct Threshold {
  uint16_t start, full;
  bool valid(int id) const {
    return start < full && full <= maximum(id) && start % step(id) == 0 && full % step(id) == 0;
  }
  bool operator==(const Threshold &t) const { return start == t.start && full == t.full; }
  float strength(float x) const {
    return x > start && full > start ? std::min(1.f, (x - start) / (full - start)) : 0.f;
  }
};
struct Settings {
  std::array<Threshold, RangeCount> thresholds{
      {{10, 75}, {110, 300}, {800, 2000}, {10, 75}, {110, 300}, {800, 2000}}};
  uint8_t mode = Off;
  std::array<Profile, 4> profiles{{{1, 2, 2, 2, 2, 1, 0, 3, 2, 0},
                                   {2, 2, 2, 2, 2, 2, 1, 3, 2, 0},
                                   {3, 2, 2, 2, 2, 3, 2, 3, 2, 0},
                                   {5, 2, 2, 2, 2, 1, 3, 3, 2, 0}}};
  const Profile &active() const { return profiles[mode - 1]; }
  bool operator==(const Settings &s) const {
    return mode == s.mode && profiles == s.profiles && thresholds == s.thresholds;
  }
};

// Three bits per setting in a versioned NVS key.
inline int encode(const Profile &p) {
  int value = 0;
  for (int i = 0; i < Count; i++)
    value |= p[i] << (3 * i);
  return value;
}
inline void decode(int value, Profile &p) {
  if (value < 0 || value >> 30)
    return;
  Profile candidate{};
  for (int i = 0; i < Count; i++) {
    candidate[i] = (value >> (3 * i)) & 7;
    if (candidate[i] >= sizes[i])
      return;
  }
  p = candidate;
}

// Invalid fields are supplied as -1. This is a relative response, not AQI.
inline float level(const Settings &s, float pm, float voc, float co2) {
  if (!s.mode)
    return 0;
  const auto &t = s.thresholds;
  if (s.mode == Smoke)
    return t[SmokePm].strength(pm);
  if (s.mode == Fragrances)
    return t[FragranceVoc].strength(voc);
  if (s.mode == Co2)
    return t[Co2Ppm].strength(co2);
  float a = t[GeigerPm].strength(pm), b = t[GeigerVoc].strength(voc),
        c = t[GeigerCo2].strength(co2);
  const float choices[] = {std::max({a, b, c}), a, b, c};
  return choices[s.active()[Source]];
}

struct Cue {
  Note notes[8]{};
  uint8_t count = 0;
  uint32_t repeat_ms = 0;
  Rgb rgb{};
  uint32_t period_ms = 0;
};
inline Cue make(const Profile &p, float strength, uint32_t seed) {
  Cue cue;
  if (strength <= 0)
    return cue;
  constexpr Rgb palette[] = {
      {255, 64, 8}, {183, 70, 255}, {32, 255, 145}, {32, 145, 255}, {255, 240, 200}};
  auto color = palette[p[Color]];
  float gain = (p[Brightness] + 1) * 0.2f * (0.25f + 0.75f * strength);
  cue.rgb = {uint8_t(color.r * gain), uint8_t(color.g * gain), uint8_t(color.b * gain)};
  cue.period_ms = 450 + uint32_t((1 - strength) * 1300) + (4 - p[Speed]) * 250;
  if (!p[Voice])
    return cue;
  float stretch = (0.6f + p[Length] * 0.2f) * (0.75f + strength * 0.65f);
  float pitch = (0.7f + p[Pitch] * 0.15f) * (0.85f + strength * 0.35f);
  uint8_t power = uint8_t((p[Intensity] + 1) * (5 + 15 * strength));
  uint32_t duration;
  if (p[Voice] != 4) {
    auto id = p[Voice] == 5 ? Recording::Gasp : static_cast<Recording>(p[Voice]);
    duration = uint32_t(waveform::duration(id) * stretch);
    cue.notes[0] = {0, duration, power, id, uint8_t(100 * pitch)};
    cue.count = 1;
    seed = seed * 1664525u + 1013904223u;
  } else {
    cue.notes[0] = {uint32_t(1760 * pitch), uint32_t(48 * stretch), power};
    cue.notes[1] = {uint32_t(2640 * pitch), uint32_t(85 * stretch), uint8_t(power * 40 / 100)};
    duration = cue.notes[0].duration_ms + cue.notes[1].duration_ms;
    cue.count = 2;
  }
  float pause = p[Voice] == 3 ? (90 + 850 * (1 - strength)) * (0.65f + (seed % 100) * 0.007f)
                              : 700 + 5200 * (1 - strength);
  cue.repeat_ms = duration + uint32_t(pause * 3 / (1 + p[Rate]));
  return cue;
}

// Audition repeats at their real spacing, bounded to four seconds.
// Slow settings play once. Short counter clicks can repeat four times.
inline Cue preview(const Profile &profile, uint8_t percent, uint32_t seed) {
  Cue cue = make(profile, percent / 100.f, seed);
  if (!cue.count)
    return cue;
  const auto count = cue.count;
  uint32_t duration = 0;
  for (int i = 0; i < count; i++)
    duration += cue.notes[i].duration_ms;
  uint32_t elapsed = duration;
  for (int i = 1; i < 4 && elapsed + cue.repeat_ms <= 4000 && cue.count + 1 + count <= 8; i++) {
    cue.notes[cue.count++] = {0, cue.repeat_ms - duration};
    for (int j = 0; j < count; j++)
      cue.notes[cue.count++] = cue.notes[j];
    elapsed += cue.repeat_ms;
  }
  return cue;
}
} // namespace reactions
