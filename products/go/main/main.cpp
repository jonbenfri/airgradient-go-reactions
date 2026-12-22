/**
 * AirGradient Go — Application Entry Point
 *
 * Standalone audio comparison build. No monitoring or network services.
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "go_hardware_board.h"
#include "go_display.h"
#include "go_input.h"
#include "go_power.h"
#include "go_buzzer.h"
#include "retained_uptime.h"
#include "audio_lab.h"

extern "C" void app_main() {
  static GoHardwareBoard board;
  retained_uptime::init();
  board.ulp_stop();
  // Keep the monitor settings partition closed throughout the test.
  board.init_buses();
  board.init_spi();
  board.init_fuel_gauge();
  int retries = 3;
  while (!board.init_bms()) {
    if (--retries == 0) {
      board.restart();
      return;
    }
    RTOS::delay_ms(300);
  }
  board.release_gpio_holds();
  auto &power = board.power();
  power.set_pm_power(false);
  power.reset_ext_watchdog();
  auto &display = board.display();
  static AudioLab lab;
  static DisplayValues screen{};
  static_assert(AudioLab::Count <= MAX_LIST_ROWS);
  screen.screen = Screen::ReactionSounds;
  lab.draw(screen.list);
  if (!display.init(screen)) {
    board.restart();
    return;
  }
  auto &sound = board.buzzer_service();
  auto queue = RTOS::queue_create(16, sizeof(Event));
  if (!queue || !sound.init() || !sound.start()) {
    board.restart();
    return;
  }
  sound.set_enabled(true);
  auto *input =
      new InputService(*board.new_touch_sensor(), board.gpio_hal(), queue, board.input_config());
  if (!input->start()) {
    board.restart();
    return;
  }
  constexpr uint64_t poll_ms = 2000, idle_ms = 10 * 60 * 1000;
  auto shutdown = [&]() {
    sound.stop();
    screen.screen = Screen::ShutdownUser;
    display.update(screen, true);
    display.flush();
    display.stop();
    display.deep_sleep();
    power.shutdown();
  };
  uint64_t next_poll = 0;
  auto last = RTOS::get_time_ms();
  while (true) {
    auto now = RTOS::get_time_ms();
    if (now >= next_poll) {
      power.reset_ext_watchdog();
      next_poll = now + poll_ms;
      const auto status = power.poll_bms();
      if (status.battery_percentage >= 0 && status.battery_percentage <= 100)
        screen.header.battery.pct = uint8_t(status.battery_percentage);
      screen.header.battery.is_plugged_in =
          bms_power_source_has_external_input(status.charger_status.power_source);
      if (status.ship_mode_request != ShipModeRequest::None) {
        sound.stop();
        power.shutdown();
        return;
      }
    }
    if (now - last >= idle_ms) {
      shutdown();
      return;
    }
    Event evt{};
    if (!RTOS::queue_receive(queue, &evt, 250) || evt.type != EventType::InputPress)
      continue;
    last = RTOS::get_time_ms();
    auto src = evt.input.source;
    if (src == InputSource::ButtonPower && evt.input.type == InputType::LongPress) {
      shutdown();
      return;
    }
    if (src == InputSource::ButtonPower || src == InputSource::ButtonBoot ||
        evt.input.type != InputType::ShortPress) {
      sound.stop();
      lab.editing = false;
    } else if (src == InputSource::TouchEnter) {
      lab.enter();
      if (lab.count) {
        sound.play(lab.notes, lab.count);
        continue;
      }
    } else
      lab.move(src == InputSource::TouchUp ? -1 : 1);
    lab.draw(screen.list);
    display.update(screen, true);
  }
}
