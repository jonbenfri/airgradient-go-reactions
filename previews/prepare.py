"""Prepare buzzer clips from the original audition masters. Run from repo root."""
import math
from pathlib import Path
import subprocess

lengths = {"cough": 860, "sneeze": 700, "geiger": 40, "gasp": 440}
for name, ms in lengths.items():
    # Reduce bass and emphasize the band used by the GO startup tones.
    # Process offline so playback needs no extra CPU or PWM duty headroom.
    raw = subprocess.check_output([
        "ffmpeg", "-loglevel", "error", "-i", f"previews/{name}.ima.wav",
        "-t", str(ms / 1000), "-ar", "12000", "-ac", "1",
        "-af", "highpass=f=450,equalizer=f=2500:t=q:w=1:g=6",
        "-f", "s16le", "-",
    ])
    if len(raw) != ms * 24:
        raise ValueError(f"Unexpected duration for {name}")
    # Smooth saturation lifts quiet detail while keeping peaks inside signed 8-bit PCM.
    samples = (int.from_bytes(raw[i:i + 2], "little", signed=True)
               for i in range(0, len(raw), 2))
    pcm = bytes(round(126 * math.tanh(sample / 8192)) & 255 for sample in samples)
    Path(f"products/go/main/buzzer/clips/{name}.pcm").write_bytes(pcm)
