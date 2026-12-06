"""Analyse a Logic 2 digital.csv of the FT81x AUDIO_OUT pin (channel 0). Usage: analyze_audio_csv.py digital.csv [sample_rate] [segment_seconds]"""
import sys, csv
import numpy as np

path = sys.argv[1]
fs = float(sys.argv[2]) if len(sys.argv) > 2 else 8e6
seg_s = float(sys.argv[3]) if len(sys.argv) > 3 else 0.5

rows = list(csv.reader(open(path)))[1:]
t = np.array([float(r[0]) for r in rows])
v = np.array([int(r[1]) for r in rows])
n = int(round((t[-1] - t[0]) * fs)) + 1
bits = np.zeros(n, dtype=np.uint8)                       # rebuild the bit stream at the capture sample rate
idx = np.round((t - t[0]) * fs).astype(np.int64)
for i in range(len(idx)):
    end = idx[i + 1] if i + 1 < len(idx) else n
    bits[idx[i]:end] = v[i]

# Carrier: rising edges
rise = idx[1:][(v[1:] == 1) & (v[:-1] == 0)]
per = np.diff(rise)
base = np.median(per[per < 100])
print(f"capture {n/fs:.3f} s at {fs/1e6:g} MS/s, {len(t)} transitions")
print(f"carrier cell: median rising-to-rising {base:.1f} ticks = {base/fs*1e6:.3f} us = {fs/base/1e3:.2f} kHz")

dec = int(round(base))                                   # one decimated value per carrier cell
m = (len(bits) // dec) * dec
duty = bits[:m].reshape(-1, dec).mean(axis=1)
cell_rate = fs / dec
per_seg = int(seg_s * cell_rate)
print(f"duty series: {cell_rate/1e3:.2f} kHz, segments of {seg_s} s")
print(" seg   t0(s)  mean   std    p2p   dominant tone (Hz)  tone amplitude(std of band)")
for s in range(len(duty) // per_seg):
    x = duty[s * per_seg:(s + 1) * per_seg]
    xm = x - x.mean()
    w = np.hanning(len(xm))
    sp = np.abs(np.fft.rfft(xm * w))
    fr = np.fft.rfftfreq(len(xm), 1 / cell_rate)
    band = (fr > 20) & (fr < 8000)
    k = np.argmax(sp * band)
    # refine the peak with parabolic interpolation
    if 1 <= k < len(sp) - 1:
        a, b, c = np.log(sp[k - 1] + 1e-12), np.log(sp[k] + 1e-12), np.log(sp[k + 1] + 1e-12)
        k = k + 0.5 * (a - c) / (a - 2 * b + c)
    f0 = k * (fr[1] - fr[0])
    print(f" {s:3d}  {s*seg_s:6.2f}  {x.mean():.3f}  {x.std():.3f}  {x.max()-x.min():.3f}   {f0:9.1f}           {2*sp[int(round(k))]/w.sum():.4f}")
