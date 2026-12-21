#pragma once
#include "buzzer/go_buzzer_types.h"
#include "rgb.h"
#include <algorithm>
#include <array>

namespace reactions {
enum Mode : uint8_t { Off, Smoke, Fragrances, Geiger };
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
constexpr uint8_t sizes[] = {5, 5, 5, 5, 5, 4, 5, 5, 5, 4};
using Profile = std::array<uint8_t, Count>;
struct Settings {
  uint8_t mode = Off;
  std::array<Profile, 3> profiles{{{1, 2, 2, 2, 2, 1, 0, 3, 2, 0},
                                   {2, 2, 2, 2, 2, 2, 1, 3, 2, 0},
                                   {3, 2, 2, 2, 2, 3, 2, 3, 2, 0}}};
  const Profile &active() const { return profiles[mode - 1]; }
  bool operator==(const Settings &s) const { return mode == s.mode && profiles == s.profiles; }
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
  auto normalize = [](float x, float start, float span) {
    return x > start ? std::min(1.f, (x - start) / span) : 0.f;
  };
  float a = normalize(pm, 10, 65), b = normalize(voc, 110, 190), c = normalize(co2, 800, 1200);
  if (s.mode == Smoke)
    return a;
  if (s.mode == Fragrances)
    return b;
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
  uint32_t duration = 0;
  auto add = [&](int hz, int ms, int weight = 100) {
    uint32_t time = std::max<uint32_t>(10, uint32_t(ms * stretch));
    cue.notes[cue.count++] = {uint32_t(hz * pitch), time,
                              uint8_t(std::max(1, power * weight / 100))};
    duration += time;
  };
  switch (p[Voice]) {
  case 1: // two raspy descending bursts
    add(960, 23);
    add(460, 40);
    add(320, 61, 65);
    add(0, 72);
    add(810, 20);
    add(510, 26);
    add(370, 38, 70);
    add(295, 56, 40);
    break;
  case 2: // intake, pause, sharp release and tail
    add(680, 65, 32);
    add(980, 58, 45);
    add(1370, 50, 55);
    add(0, 55);
    add(3350, 23);
    add(2090, 35);
    add(1160, 65, 75);
    add(730, 85, 35);
    break;
  case 3:
    for (int i = 0; i < 3; i++) {
      seed = seed * 1664525u + 1013904223u;
      add(1100 + int(seed >> 20), 12, 100 - i * 25);
    }
    break;
  case 4:
    add(1760, 48);
    add(2640, 85, 40);
    break;
  }
  float pause = p[Voice] == 3 ? (90 + 850 * (1 - strength)) * (0.65f + (seed % 100) * 0.007f)
                              : 700 + 5200 * (1 - strength);
  cue.repeat_ms = duration + uint32_t(pause * 3 / (1 + p[Rate]));
  return cue;
}
} // namespace reactions
