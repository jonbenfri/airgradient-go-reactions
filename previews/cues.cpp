// Emit the same commands the GO schedules, at two simulated sensor levels.
#include "go_reactions.h"
#include <cstdio>
#include <vector>
#include <fstream>
int main() {
  reactions::Settings settings;
  for (int mode = 1; mode <= 4; ++mode) {
    settings.mode = mode;
    const char *files[] = {"cough", "sneeze", "geiger", "gasp"};
    std::ifstream file(std::string("products/go/main/buzzer/clips/") + files[mode - 1] + ".pcm",
                       std::ios::binary);
    std::vector<int8_t> data((std::istreambuf_iterator<char>(file)), {});
    if (data.size() != waveform::duration(static_cast<Recording>(mode)) * waveform::samples_per_ms)
      return 1;
    for (int high = 0; high <= 1; ++high) {
      float strength = reactions::level(settings, mode == 1 ? (high ? 75 : 23) : 0,
                                        mode == 2 ? (high ? 300 : 148) : 0,
                                        mode >= 3 ? (high ? 2000 : 1040) : 0);
      auto &p = settings.active();
      for (unsigned t = 0; t < 4000;) {
        auto cue = reactions::make(p, strength, t + high * 4000);
        printf("%d %d %u %d %d %d %d %u", mode, high, t, p[reactions::Effect], cue.rgb.r, cue.rgb.g,
               cue.rgb.b, cue.period_ms);
        waveform::Player player(data.data(), cue.notes[0]);
        for (int i = 0; i < player.output; i++)
          printf(" %d", player.sample(i));
        puts("");
        t += cue.repeat_ms;
      }
    }
  }
}
