// Emit the same commands the GO schedules, at two simulated sensor levels.
#include "go_reactions.h"
#include <cstdio>
int main() {
  reactions::Settings settings;
  for (int mode = 1; mode <= 3; ++mode) {
    settings.mode = mode;
    for (int high = 0; high <= 1; ++high) {
      float strength = reactions::level(settings, mode == 1 ? (high ? 75 : 23) : 0,
                                        mode == 2 ? (high ? 300 : 148) : 0,
                                        mode == 3 ? (high ? 2000 : 1040) : 0);
      auto &p = settings.active();
      for (unsigned t = 0; t < 4000;) {
        auto cue = reactions::make(p, strength, t + high * 4000);
        printf("%d %d %u %d %d %d %d %u", mode, high, t, p[reactions::Effect], cue.rgb.r, cue.rgb.g,
               cue.rgb.b, cue.period_ms);
        for (int i = 0; i < cue.count; ++i) {
          auto n = cue.notes[i];
          printf(" %u %u %d", n.freq_hz, n.duration_ms, n.intensity);
        }
        puts("");
        t += cue.repeat_ms;
      }
    }
  }
}
