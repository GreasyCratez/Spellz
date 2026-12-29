#!/usr/bin/env python3
"""Spectrograms and level / click figures of build/demos/*.wav  ->  build/demos/sheet.png"""
import glob, os, wave
import numpy as np
from PIL import Image, ImageDraw
D = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "demos")
tiles = []
for p in sorted(glob.glob(os.path.join(D, "*.wav"))):
    w = wave.open(p)
    x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(np.float32).reshape(-1, 2) / 32768
    m = x.mean(1)
    n, hop = 2048, 1024
    fr = np.lib.stride_tricks.sliding_window_view(m, n)[::hop] * np.hanning(n)
    S = np.abs(np.fft.rfft(fr, axis=1)) / (n / 4)
    f = np.fft.rfftfreq(n, 1 / 44100)
    band = lambda a, b: 10 * np.log10((S[:, (f >= a) & (f < b)] ** 2).sum() + 1e-12)
    tot = band(20, 22050)
    d2 = np.abs(np.diff(x[:, 0], 2))
    print("%-24s rms %6.1f dB  lows %+5.1f  mids %+5.1f  2-6k %+5.1f  >6k %+5.1f  max d2 %.2f  DC %+.4f  L/R %.2f" % (os.path.basename(p)[:-4], 10 * np.log10((m ** 2).mean() + 1e-12),
          band(20, 150) - tot, band(150, 2000) - tot, band(2000, 6000) - tot, band(6000, 22050) - tot, d2.max(), m.mean(), np.corrcoef(x[:, 0], x[:, 1])[0, 1]))
    db = np.clip((20 * np.log10(S + 1e-6) + 90) / 80, 0, 1)
    idx = np.clip((np.geomspace(30, 20000, 140) / (44100 / n)).astype(int), 0, S.shape[1] - 1)
    im = Image.fromarray((db[:, idx].T[::-1] * 255).astype("uint8")).resize((420, 140))
    t = Image.new("L", (420, 154), 0); t.paste(im, (0, 14)); ImageDraw.Draw(t).text((3, 1), os.path.basename(p)[:-4], fill=255)
    tiles.append(t)
cols = 4
sheet = Image.new("L", (cols * 424, ((len(tiles) + cols - 1) // cols) * 158), 90)
for i, t in enumerate(tiles):
    sheet.paste(t, (i % cols * 424, i // cols * 158))
sheet.save(os.path.join(D, "sheet.png"))
