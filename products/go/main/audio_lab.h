#pragma once
#include "buzzer/go_waveform.h"
#include "go_types.h"
#include <cstdio>

struct AudioLab {
  enum Row { Title, Clip, Level, Hz, Original, OneBit, Resonant, Compare, Ping, Tone, Count };
  int row = Original, clip = 1, level = 20, hz = 2700;
  bool editing = false;
  Note notes[5]{};
  int count = 0;

  void move(int delta) {
    if (!editing)
      row = 1 + (row - 1 + delta + Count - 1) % (Count - 1);
    else if (row == Clip)
      clip = (clip + delta + 4) % 4;
    else if (row == Level)
      level = std::clamp(level - delta * 10, 10, 100);
    else
      hz = std::clamp(hz - delta * 100, 1500, 4000);
  }
  void enter() {
    count = 0;
    if (row <= Hz) {
      editing = !editing;
      return;
    }
    auto power = static_cast<uint8_t>(level);
    if (row == Ping) {
      notes[count++] = {2112, 67, power};
      notes[count++] = {3168, 119, uint8_t(level * 40 / 100)};
    } else if (row == Tone) {
      notes[count++] = {uint32_t(hz), 250, power};
    } else {
      auto id = static_cast<Recording>(clip + 1);
      for (int i = Original; i <= Resonant; i++) {
        if (row != Compare && row != i)
          continue;
        if (count)
          notes[count++] = {0, 500};
        notes[count++] = {uint32_t(hz), waveform::duration(id), power, id,
                          100,          Playback(i - Original)};
      }
    }
  }
  template <class List> void draw(List &list) const {
    constexpr const char *clips[] = {"Cough", "Sneeze", "Geiger", "Gasp"};
    const char *labels[] = {"AUDIO TEST", "Clip",        "Level",      "Carrier", "A  Original",
                            "B  One-bit", "C  Resonant", "Play A B C", "Ping",    "Test tone"};
    list.row_count = Count;
    list.selected_row = row;
    for (int i = 0; i < Count; i++) {
      auto &text = list.rows[i].text;
      bool edit = editing && row == i;
      if (i == Clip)
        snprintf(text, sizeof(text), "Clip: %s%s%s", edit ? "<" : "", clips[clip], edit ? ">" : "");
      else if (i == Level || i == Hz)
        snprintf(text, sizeof(text), "%s %s%d%s%s", i == Hz ? "Hz" : "Level", edit ? "<" : "",
                 i == Hz ? hz : level, i == Hz ? "" : "%", edit ? ">" : "");
      else
        snprintf(text, sizeof(text), "%s", labels[i]);
    }
  }
};
