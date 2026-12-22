# AirGradient GO audio test

This experimental branch boots directly to an audio menu. It skips sensor
monitoring, tracking, radios and the startup chime. Test settings reset at
boot. The buzzer works even if sound is disabled in the normal firmware.

For a GO already running Reactions in ota_1, stop tracking, connect USB and
run these commands from the repository. Leave USB connected until verification
finishes. See [USB requirements](#repeat-usb-updates-on-linux).

```bash
git fetch origin audio-test &&
git switch audio-test &&
./update-go.sh --deploy
```

Start at arm's length with the default Sneeze and Level 20%. Select **Play A B C**
with Down and press Enter. The same recording plays three times with half a
second of silence between tests. Compare loudness and recognizability separately.

| Row | Action |
| --- | --- |
| Clip | Choose Sneeze, Geiger, Gasp or Cough |
| Level | Adjust drive from 10 to 100% in steps of 10 |
| Hz | Adjust C and Test tone from 1500 to 4000 Hz in steps of 100 |
| A Original | Play the recording at its native pitch and duration |
| B One-bit | Switch the ultrasonic carrier on for positive waveform peaks |
| C Resonant | Use the clip's changing loudness to drive a tone, initially 2700 Hz |
| Play A B C | Compare all three methods in order |
| Ping | Play the two-tone reference |
| Test tone | Play a quarter-second tone at the selected frequency |

Up and Down move the highlight. Enter plays or toggles editing. While editing,
Up raises values and Down lowers them. Tap Power to stop. Hold Power to shut
down. The unit also shuts down after ten idle minutes. No sound plays on boot.
The level controls electrical drive. Perceived volume can vary sharply.

## Restore normal monitoring

Reinstall the full firmware using the main branch. Both deployments leave the
original ota_0 intact. Switching Git branches alone does not change the GO.

```bash
git switch main && ./update-go.sh --deploy
```

## Repeat USB updates on Linux

Run [update-go.sh](update-go.sh) from this checkout on audio-test with ESP-IDF 5.5
installed. Each command fast-forwards from origin/audio-test and builds the GO.
Keep tracked files clean. Use only with a trusted origin.

- `./update-go.sh --build-only` builds without USB.
- `./update-go.sh --check` also checks the backup and reads the GO over USB.
  The device resets during checks. No flash writes occur.
- `./update-go.sh --deploy` includes those checks, writes the application to
  ota_1 at 0x210000 and verifies it. Stop tracking and close serial monitors
  first. Keep USB connected through DEPLOYMENT SUCCESSFUL.

USB modes require a 4 MB ESP32-C5 GO already booting custom firmware from
ota_1 with the original ota_0 intact and no flash encryption or secure boot.
The script replaces the selected application in place. An interrupted write
can require USB recovery. Keep the full backup private and available.

The script uses GO_IDF, then IDF_PATH, then
`$HOME/hobbies/software/esp/esp-idf`. Set GO_BACKUP to an absolute directory
if there is more than one backup or it lives outside `../backups/GO-*`.
It must contain original-flash.bin, SHA256SUMS and flash-info.txt with the
esptool BASE MAC used to identify the USB device.

## Normal firmware features on main

An unofficial fork of [AirGradient firmware](https://github.com/Open-Air-Foundation/firmware-mono)
with four optional sound and light profiles for the portable GO.

Open **Settings → Sound & Light**. Press Enter on Mode, change it with Up or Down,
then press Enter to save. Enable **Operations → Buzzer** for sound and select
**Display & Touch → LED Brightness** above Off for light. Start with low intensity.
Select Off under Mode to restore the regular indicator.

Open **Thresholds** to set where sound and light start and reach full strength.
Up increases a slider and Down decreases it. For a test at TVOC 104, choose
Fragrances, set TVOC above to 100 and TVOC full to 120 for a 20% response.
**LED settings → Master LED** controls the same brightness as Display & Touch.
The usual AQI or CO₂ indicator pauses while a reaction mode is selected.

To test without tracking, open **Sound & Light → Sound & preview** after
selecting a mode. Choose a sound, enable Buzzer and press Enter on Play low,
Play medium or Play high. Back stops the preview.

| Mode | Response | Simulation with sound | Audio |
| --- | --- | --- | --- |
| Smoke | PM2.5 drives a double cough and breathing ember LEDs | [Watch](previews/smoke.mp4) | [WAV](previews/smoke.wav) |
| Fragrances | TVOC index drives a sneeze and violet glow | [Watch](previews/fragrances.mp4) | [WAV](previews/fragrances.wav) |
| Geiger | Strongest input drives recorded counter clicks and blinking mint LEDs | [Watch](previews/geiger.mp4) | [WAV](previews/geiger.wav) |
| CO2 | CO2 drives a gasp and breathing blue LEDs | [Watch](previews/co2.mp4) | [WAV](previews/co2.wav) |

Each eight-second simulation switches from low to full response halfway through.
The examples use five LEDs and the same recording playback code as the firmware.
The [four source clips](previews/sources.txt) are CC0. Actual brightness,
tone and timing depend on the hardware. Run `python3 previews/render.py` on Linux
with g++, Pillow, NumPy, DejaVu Sans and FFmpeg to regenerate them.

See [controls and thresholds](products/go/docs/ui_manager.md#sound-and-light).
These effects cannot identify smoke or perfume, detect radiation or replace safety alarms.

## Upstream firmware

This repository contains the AirGradient ESP-IDF firmware monorepo for
AirGradient product models.

The project is organized around shared reusable components and thin
product-specific application roots. The goal is to keep firmware logic
testable, readable, and reusable across multiple AirGradient devices.

## Current Status

Today it includes:

- shared firmware components under `components/`
- the **AirGradient Go** portable monitor under `products/go/`
- the **AirGradient ONE Generation 10** indoor monitor under `products/oneopenair` (_In development_)
- a thin reference ESP-IDF product under `products/reference/`
- host-side test entrypoints under `tests/`

## Repository Layout

- `components/` - shared AirGradient ESP-IDF components, including shared
  drivers, HALs, services, and third-party code when it belongs to a shared
  component responsibility
- `products/` - AirGradient product-specific ESP-IDF application roots
- `tests/` - top-level host-test entrypoint
- `vhub/` - product-specific manual release-verification templates

## Key Ideas

- shared capability code lives in `components/`
- product-specific wiring and BSP live in `products/`
- application logic should stay host-testable where practical
- product application roots should stay thin

## Build Firmware

Source your installed ESP-IDF environment in the same shell before building.
Adjust the example export-script path to your installation.

```sh
. "$HOME/Tools/esp/esp-idf/export.sh"

# AirGradient Go
idf.py -C products/go build

# OneOpenAir (ONE Generation 10)
idf.py -C products/oneopenair build

# Reference product
idf.py -C products/reference build
```

## Release Firmware

Firmware releases use product-prefixed Git tags and the repository-level
[`release.yml`](.github/workflows/release.yml) workflow. Each releasable product
owns a tag prefix and a product-specific release job within that workflow.

| Tag Pattern | Product | Published Output |
|---|---|---|
| `go-vMAJOR.MINOR.PATCH` | AirGradient Go | Versioned firmware bundle ZIP attached to a GitHub Release |

Reference is a smoke-test product and has no release tag. Future shipping
products extend the same workflow with their own tag trigger and release job.

## Run Host Tests

```sh
cmake -S tests -B tests/build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
```

## Continuous Integration

Pull requests and pushes to `main` use the shared build selector in
[`select_builds.py`](.github/scripts/select_builds.py). Firmware products are
discovered from product directories containing a `CMakeLists.txt` file.

| Changed Files | Firmware Builds | Host Tests |
|---|---|---|
| Documentation and known non-build tooling only | Skipped | Skipped |
| One product's production files | Changed product | Run |
| Shared component production files | All products | Run |
| Host-test files only | Skipped | Run |
| Unknown or unclassified files | All products | Run |

[`firmware-build.yml`](.github/workflows/firmware-build.yml) builds the selected
products with ESP-IDF v5.5.6. The workflow caches managed components using the
dependency lockfiles and manifests, but does not cache build directories or
upload firmware binaries. [`host-tests.yml`](.github/workflows/host-tests.yml)
uses the same ESP-IDF version and managed-component cache.

Both workflows retain an always-reporting result job when compilation is
intentionally skipped. Dependency resolution must not modify the committed
`dependencies.lock` file.

## Editor Compile Database

For clangd or Neovim LSP, this repo can generate compile databases in multiple
build roots:

- `tests/build/compile_commands.json` for native host tests
- `products/go/build/compile_commands.json` for the AGo ESP-IDF build
- `products/reference/build/compile_commands.json` for the reference ESP-IDF build

To create a single root-level `compile_commands.json` for editor discovery,
build whichever targets you need, then merge them:

```sh
python scripts/merge_compile_commands.py
```

The merge prefers host-test entries for shared files that appear in both
databases, then includes the remaining firmware-only entries.

## Documentation

Start at the layer that matches your task:

- [`components/README.md`](components/README.md) — shared component layout;
  each component carries its own `README.md`
- [`products/README.md`](products/README.md) — product application roots;
  start with its `README.md`, then follow links to architecture and topic docs
- [`tests/README.md`](tests/README.md) — host-test workflow
- [`vhub/README.md`](vhub/README.md) — manual release-verification templates
- [`docs/local_http_api.md`](docs/local_http_api.md) — product-neutral local
  HTTP API and mDNS discovery, with links to product support

Before creating or updating documentation, read the documentation guide:

- [`docs/GUIDE.md`](docs/GUIDE.md) — purpose, ownership, writing, maintenance,
  and style rules for first-party documentation
- [`docs/templates/`](docs/templates) — copy-pasteable templates per doc type

## Contributing

Before opening a PR, verify the checks relevant to the change:

- Production code changes require builds of the affected firmware products.
  See [Build Firmware](#build-firmware).
- Application logic changes require relevant host tests. Host tests cover
  application logic in shared components and products; concrete drivers are
  verified on hardware. See the [testing boundary](tests/README.md#scope).
- Shared interface changes require the existing affected host tests to pass.
- Test-only changes require the affected host tests to build and pass.
- Documentation-only changes require Markdown checks, not firmware or host builds.

Follow [tests/README.md](tests/README.md) for native setup and commands. Run native
tests in a separate shell from the ESP-IDF environment. Record checks performed
and any pending hardware verification or checks blocked by the environment.

Update related documentation after the implementation changes are complete and
before final verification. For Markdown changes, run the documentation lint or
the full pre-commit suite.

Before opening a PR, review the relevant product template under [`vhub/`](vhub).
Update it when the change affects behavior that manual QA can observe through
the device, hardware, serial logs, network interfaces, or server data.
Internal-only changes do not require a template update.

Install the pre-commit hook once per clone so staged Markdown is checked and
staged C/C++ files are formatted locally before each commit:

```sh
pip install pre-commit
pre-commit install
```

The same pre-commit hooks run on every pull request via
[`pre-commit.yml`](.github/workflows/pre-commit.yml), including `clang-format`
and Markdown lint. PRs that fail formatting or lint checks are blocked.

GitHub Actions applies the change-aware firmware and host-test policy described
in [Continuous Integration](#continuous-integration) on every pull request and
push to `main`.

To run the hooks on the currently staged files before committing:

```sh
pre-commit run
```
