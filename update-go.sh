#!/usr/bin/env bash
# Repeat updates for a GO with factory firmware in ota_0 and custom firmware in ota_1.
set -eo pipefail
stop() { echo "STOP: $*" >&2; exit 1; }
case "$*" in
    --build-only|--check|--deploy) mode=$1 ;;
    *) echo "Usage: ./update-go.sh --build-only | --check | --deploy"; exit 2 ;;
esac
cd "$(dirname "$(realpath "$0")")"
root=$PWD
echo "=== Updating audio-test ==="
[[ $(git branch --show-current) == audio-test ]] || stop "Switch to audio-test first"
git diff --quiet HEAD -- || stop "Save tracked changes before updating"
before=$(git rev-parse HEAD)
GIT_TERMINAL_PROMPT=0 git pull --ff-only origin audio-test
[[ $(git rev-parse HEAD) == "$(git rev-parse FETCH_HEAD)" ]] || stop "Local commits differ from origin/audio-test"
if ! git diff --quiet "$before" HEAD -- update-go.sh; then
    exec bash "$root/update-go.sh" "$mode"
fi
git log -1 --oneline

echo "=== Activating ESP-IDF ==="
export PATH="${GO_TOOL_PATH:-/usr/bin:/bin}:$PATH"
idf=${GO_IDF:-${IDF_PATH:-$HOME/hobbies/software/esp/esp-idf}}
[[ -r "$idf/export.sh" ]] || stop "Set GO_IDF to the ESP-IDF 5.5 directory"
source "$idf/export.sh"
idf.py --version
echo "=== Building GO ==="
cd "$root/products/go"
idf.py build
bin=build/airgradient-go.bin
size=$(stat -c %s "$bin")
(( size > 0 && size <= 0x1f0000 )) || stop "Invalid application size"
echo "$size bytes, $((0x1f0000-size)) bytes free"
sha256sum "$bin"
[[ $mode != --build-only ]] || { echo "=== BUILD SUCCESSFUL ==="; exit 0; }

echo "=== Verifying original backup ==="
if [[ -z ${GO_BACKUP:-} ]]; then
    shopt -s nullglob
    backups=("$root"/../backups/GO-*/original-flash.bin)
    (( ${#backups[@]} == 1 )) || stop "Set GO_BACKUP to one original backup directory"
    GO_BACKUP=$(dirname "${backups[0]}")
fi
umask 077
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cp "$bin" "$tmp/app.bin"
python -m esptool --chip esp32c5 image_info "$tmp/app.bin" > "$tmp/image.txt"
port=$(python - "$GO_BACKUP" <<'PY'
import hashlib, pathlib, re, sys
folder = pathlib.Path(sys.argv[1])
flash = (folder / "original-flash.bin").read_bytes()
digest = hashlib.sha256(flash).hexdigest()
if len(flash) != 0x400000 or not re.search(
    rf"^{digest} [ *]original-flash\.bin$", (folder / "SHA256SUMS").read_text(), re.M
):
    sys.exit("STOP: Original flash size or checksum mismatch")
match = re.search(r"^BASE MAC:\s*((?:[\da-f]{2}:){5}[\da-f]{2})\s*$",
                  (folder / "flash-info.txt").read_text(), re.I | re.M)
if not match:
    sys.exit("STOP: Missing BASE MAC in backup flash-info.txt")
print("/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_"
      + match[1].upper() + "-if00")
PY
)
[[ -c "$port" && -r "$port" && -w "$port" ]] || stop "Connect the backed-up GO and check USB permissions"
esp=(python -m esptool --chip esp32c5 --port "$port" --baud 460800)
echo "=== Checking connected GO, original slot and boot selection ==="
"${esp[@]}" flash_id > "$tmp/device.txt"
grep -qi 'Detected flash size: 4MB' "$tmp/device.txt" || stop "Expected 4 MB flash"
# Read from the partition table through the end of ota_0. Includes private NVS.
"${esp[@]}" read_flash 0x8000 0x208000 "$tmp/current.bin" > "$tmp/read.log" || stop "USB read failed"
python - "$GO_BACKUP" "$tmp/current.bin" <<'PY'
from pathlib import Path
import struct, sys, zlib

stock = (Path(sys.argv[1]) / "original-flash.bin").read_bytes()
live = Path(sys.argv[2]).read_bytes()
built = Path("build/partition_table/partition-table.bin").read_bytes()
if live[:4096] != stock[0x8000:0x9000]:
    sys.exit("STOP: Partition table differs from backup")
def layout(data):
    return [struct.unpack_from("<HBBII16sI", data, i * 32) for i in range(5)]

entries = layout(live)
if (entries != layout(built) or any(row[0] != 0x50aa for row in entries)
        or entries[1][1:5] != (1, 0, 0xf000, 0x2000)
        or entries[3][1:5] != (0, 16, 0x20000, 0x1f0000)
        or entries[4][1:5] != (0, 17, 0x210000, 0x1f0000)
        or entries[4][-1] != 0 or live[160:162] == b"\xaa\x50" or built[160:162] == b"\xaa\x50"):
    sys.exit("STOP: Unexpected partition layout")
if stock[0x20000] != 0xe9 or live[0x18000:] != stock[0x20000:0x210000]:
    sys.exit("STOP: Original ota_0 does not match backup")
records = []
for offset in (0x7000, 0x8000):
    seq, state, crc = struct.unpack_from("<I20xII", live, offset)
    if seq == 0xffffffff:
        continue
    if not seq or crc != zlib.crc32(live[offset:offset+4], 0xffffffff):
        sys.exit("STOP: Invalid OTA record")
    if state not in (2, 0xffffffff):
        sys.exit("STOP: Unconfirmed or failed OTA state")
    records.append(seq)
if not records or max(records) % 2:
    sys.exit("STOP: ota_1 is not selected")
print("Original ota_0 verified. Custom ota_1 selected.")
PY
[[ $mode != --check ]] || { echo "=== CHECKS PASSED, NO FLASH WRITES ==="; exit 0; }
echo "=== Writing ota_1 only. Keep USB connected ==="
"${esp[@]}" write_flash 0x210000 "$tmp/app.bin"
echo "=== Verifying ota_1 ==="
"${esp[@]}" verify_flash 0x210000 "$tmp/app.bin"
echo "=== DEPLOYMENT SUCCESSFUL ==="
