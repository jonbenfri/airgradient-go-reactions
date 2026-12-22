"""Expand the audition masters into signed 8-bit mono PCM. Run from repo root."""
from pathlib import Path
import subprocess

lengths = {"cough": 860, "sneeze": 700, "geiger": 40, "gasp": 440}
for name in ("cough", "sneeze", "geiger", "gasp"):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", f"previews/{name}.ima.wav",
                    "-t", str(lengths[name] / 1000), "-ar", "12000", "-ac", "1", "-f", "s8",
                    f"products/go/main/buzzer/clips/{name}.pcm"], check=True)
