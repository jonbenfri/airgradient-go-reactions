"""Run python3 previews/render.py at the repo root with Pillow, NumPy, FFmpeg and g++."""
import math
import subprocess as sp
import tempfile
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

out = Path(__file__).parent
with tempfile.TemporaryDirectory() as d:
    exe = d + "/cues"
    sp.run(["g++", "-std=c++17", "-Iproducts/go/main", "-Icomponents/airgradient-common/include",
            "previews/cues.cpp", "-o", exe], check=True)
    cues = [list(map(int, row.split())) for row in sp.check_output(exe, text=True).splitlines()]

fonts = [ImageFont.truetype("DejaVuSans" + style + ".ttf", size)
         for style, size in [("-Bold", 15), ("-Bold", 40), ("", 20), ("", 15)]]
names = ["Smoke", "Fragrances", "Geiger"]
labels = [("Cough", "Ember breath", "PM2.5", 23, 75, "µg/m³"),
          ("Sneeze", "Steady violet", "TVOC index", 148, 300, ""),
          ("Static", "Mint blink", "CO₂", 1040, 2000, "ppm")]
rate = 48000
fps = 20
for mode, name in enumerate(names, 1):
    audio = np.zeros(rate * 8)
    lights = {}
    for m, high, start, effect, r, g, b, period, *notes in cues:
        if m != mode:
            continue
        lights[high] = effect, np.array([r, g, b]), period
        pos = (4000 * high + start) * 48
        for hz, ms, power in zip(*[iter(notes)] * 3):
            samples = audio[pos:pos + ms * 48]
            if hz:
                # Approximate the piezo with a band-limited PWM waveform.
                phase = np.arange(len(samples)) * (2 * math.pi * hz / rate)
                for k in range(1, 1 + 8400 // hz):
                    samples += .18 * np.sin(math.pi * k * power / 200) * np.cos(k * phase) / k
            pos += ms * 48
    base = out / name.lower()
    with wave.open(str(base) + ".wav", "wb") as wav:
        wav.setparams((1, 2, rate, 0, "NONE", ""))
        wav.writeframes((audio * 32767).astype("<i2").tobytes())
    video = sp.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt",
                      "rgb24", "-s", "640x360", "-r", str(fps), "-i", "-", "-i", str(base)+".wav",
                      "-pix_fmt", "yuv420p", "-c:v", "libx264", "-threads", "2", "-crf", "18",
                      "-movflags", "+faststart", str(base)+".mp4"], stdin=sp.PIPE)
    sound, light, source, low, peak, unit = labels[mode-1]
    for f in range(8 * fps):
        high = f // (4 * fps)
        effect, color, period = lights[high]
        phase = (f * 50 % 4000) % period / period
        gain = {1: .5+.5*math.cos(2*math.pi*phase), 2: 1, 3: int(phase < .5)}[effect]
        frame = Image.new("RGB", (640, 360), "#0d141d")
        draw = ImageDraw.Draw(frame)
        accent = tuple(lights[1][1])
        draw.text((36, 27), "AIRGRADIENT   /   GO      +      SIMULATION", "#9fb3c6", fonts[0])
        draw.text((36, 62), name, "white", fonts[1])
        draw.text((37, 119), sound + "   ·   " + light, accent, fonts[2])
        draw.rounded_rectangle((36, 168, 604, 260), 24, "#192430")
        for x in range(116, 525, 102):
            for radius in range(42, 0, -1):
                intensity = gain * (1 if radius <= 14 else .5 * math.exp((14-radius)/9))
                rgb = np.minimum(255, np.array([25, 36, 48])+color*intensity).astype(int)
                draw.ellipse((x-radius,214-radius,x+radius,214+radius), fill=tuple(rgb))
        draw.text((37, 284), f"{source}    {peak if high else low} {unit}", "white", fonts[2])
        draw.text((603, 289), "FULL RESPONSE" if high else "LOW RESPONSE", accent, fonts[0], anchor="ra")
        draw.rectangle((36, 328, 604, 331), "#344256")
        draw.rectangle((36, 328, 36+568*(f+1)/160, 331), accent)
        video.stdin.write(frame.tobytes())
    video.stdin.close()
    assert video.wait() == 0
