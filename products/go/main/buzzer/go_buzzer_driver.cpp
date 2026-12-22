/**
 * AirGradient Go -- LEDC buzzer driver implementation
 *
 * Drives the HYG-8503A magnetic buzzer through LEDC PWM via an NPN
 * low-side switch.  Contains all ESP-IDF LEDC dependencies; not linked
 * into host tests.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "go_buzzer_driver.h"

#include "ag_log.h"
#ifndef TEST_HOST
#include "freertos/FreeRTOS.h"
#endif

static constexpr const char *TAG = "LedcBuzzer";

// ---------------------------------------------------------------------------
// LEDC configuration constants
// ---------------------------------------------------------------------------

static constexpr uint32_t LEDC_DUTY_RESOLUTION_BITS = 10;
static constexpr uint32_t LEDC_DUTY_MAX = (1u << LEDC_DUTY_RESOLUTION_BITS); // 1024
static constexpr uint32_t LEDC_MIN_DUTY = 1; ///< Minimum audible edge

// ===========================================================================
// Construction
// ===========================================================================

LedcBuzzer::LedcBuzzer(const Config &config) : _config(config) {}

// ===========================================================================
// Public interface
// ===========================================================================

bool LedcBuzzer::init() {
#ifndef TEST_HOST
  // 1. Configure LEDC timer
  ledc_timer_config_t timer_cfg = {};
  timer_cfg.speed_mode = LEDC_LOW_SPEED_MODE;
  timer_cfg.timer_num = static_cast<ledc_timer_t>(_config.ledc_timer);
  timer_cfg.duty_resolution = static_cast<ledc_timer_bit_t>(LEDC_DUTY_RESOLUTION_BITS);
  timer_cfg.freq_hz = _config.default_freq_hz;
  timer_cfg.clk_cfg = LEDC_AUTO_CLK;

  if (ledc_timer_config(&timer_cfg) != ESP_OK) {
    AG_LOGE(TAG, "timer config failed");
    return false;
  }

  // 2. Configure LEDC channel with duty 0 (muted)
  ledc_channel_config_t ch_cfg = {};
  ch_cfg.speed_mode = LEDC_LOW_SPEED_MODE;
  ch_cfg.channel = static_cast<ledc_channel_t>(_config.ledc_channel);
  ch_cfg.timer_sel = static_cast<ledc_timer_t>(_config.ledc_timer);
  ch_cfg.intr_type = LEDC_INTR_DISABLE;
  ch_cfg.gpio_num = _config.pin;
  ch_cfg.duty = 0;
  ch_cfg.hpoint = 0;

  if (ledc_channel_config(&ch_cfg) != ESP_OK) {
    AG_LOGE(TAG, "channel config failed");
    return false;
  }

  // 3. Mark ready
  _ledc_ready = true;
  AG_LOGI(TAG, "init ok (pin %d, freq %lu Hz)", _config.pin,
          static_cast<unsigned long>(_config.default_freq_hz));
  return true;
#else
  _ledc_ready = true;
  return true;
#endif
}

bool LedcBuzzer::set_freq(uint32_t freq_hz) { return play_note(freq_hz, 100); }

bool LedcBuzzer::play_note(uint32_t freq_hz, uint8_t intensity) {
  if (!_ledc_ready) {
    return false;
  }

#ifndef TEST_HOST
  if (_audio_timer && esp_timer_stop_blocking(_audio_timer, portMAX_DELAY) != ESP_OK)
    return false;
  auto mode = LEDC_LOW_SPEED_MODE;
  auto channel = static_cast<ledc_channel_t>(_config.ledc_channel);
  auto timer = static_cast<ledc_timer_t>(_config.ledc_timer);

  if (freq_hz == 0) {
    // Mute: set duty to 0
    if (ledc_set_duty(mode, channel, 0) != ESP_OK) {
      return false;
    }
    return ledc_update_duty(mode, channel) == ESP_OK;
  }

  // Set timer frequency
  if (ledc_set_freq(mode, timer, freq_hz) != ESP_OK) {
    return false;
  }

  // Compute duty from duty_percent, enforce minimum of 1
  uint32_t duty = (LEDC_DUTY_MAX * _config.duty_percent * intensity) / 10000;
  if (duty < LEDC_MIN_DUTY) {
    duty = LEDC_MIN_DUTY;
  }

  if (ledc_set_duty(mode, channel, duty) != ESP_OK) {
    return false;
  }
  return ledc_update_duty(mode, channel) == ESP_OK;
#else
  (void)freq_hz;
  (void)intensity;
  return true;
#endif
}

#ifndef TEST_HOST
namespace {
extern const int8_t cough[] asm("_binary_cough_pcm_start");
extern const int8_t sneeze[] asm("_binary_sneeze_pcm_start");
extern const int8_t geiger[] asm("_binary_geiger_pcm_start");
extern const int8_t gasp[] asm("_binary_gasp_pcm_start");
constexpr uint32_t carrier_hz = 24000;
constexpr uint32_t tick_us = 1000 / waveform::samples_per_ms;
} // namespace

// Task-dispatched timer. Skip late frames instead of queuing a burst of
// duty updates after radio or flash activity. The buzzer worker owns stop.
void LedcBuzzer::render(void *arg) {
  auto &self = *static_cast<LedcBuzzer *>(arg);
  auto channel = static_cast<ledc_channel_t>(self._config.ledc_channel);
  auto elapsed = esp_timer_get_time() - self._start_us;
  int frame = int(elapsed * waveform::samples_per_ms / 1000);
  auto &player = self._player;
  uint32_t duty = 0;
  if (frame < player.output) {
    // Keep peak duty below the normal tone limit on the low-side switch.
    int ramp = std::min<int>({frame, player.output - 1 - frame, 24});
    duty = (128 * ramp / 24 + player.sample(frame)) * LEDC_DUTY_MAX * self._config.duty_percent /
           25600;
  }
  ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty);
  ledc_update_duty(LEDC_LOW_SPEED_MODE, channel);
}
#endif

bool LedcBuzzer::play_recording(const Note &note) {
#ifndef TEST_HOST
  if (!set_freq(0))
    return false;
  const int8_t *pcm = nullptr;
  switch (note.recording) {
  case Recording::Cough:
    pcm = cough;
    break;
  case Recording::Sneeze:
    pcm = sneeze;
    break;
  case Recording::Gasp:
    pcm = gasp;
    break;
  case Recording::Geiger:
    pcm = geiger;
    break;
  default:
    return false;
  }
  if (!_audio_timer) {
    esp_timer_create_args_t args{};
    args.callback = render;
    args.arg = this;
    args.name = "go_audio";
    args.skip_unhandled_events = true;
    if (esp_timer_create(&args, &_audio_timer) != ESP_OK)
      return false;
  }
  if (ledc_set_freq(LEDC_LOW_SPEED_MODE, static_cast<ledc_timer_t>(_config.ledc_timer),
                    carrier_hz) != ESP_OK)
    return false;
  _player = waveform::Player(pcm, note);
  _start_us = esp_timer_get_time();
  return esp_timer_start_periodic(_audio_timer, tick_us) == ESP_OK;
#else
  (void)note;
  return false;
#endif
}
