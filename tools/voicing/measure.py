# Measure a guitar recording by numbers: spectral balance, the harmonic make-up
# of held notes, how notes attack and decay, dynamics, stereo and echoes.
# Usage: python -I measure.py track.wav start end [label]
import sys

import numpy as np
import soundfile as sf
from scipy import signal

path, start, end = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
label = sys.argv[4] if len(sys.argv) > 4 else path

x, sr = sf.read(path, dtype="float32", always_2d=True)
a, b = int(start * sr), min(len(x), int(end * sr))
stereo = x[a:b]
mid = stereo.mean(axis=1)


def db(power):
    return 10 * np.log10(np.maximum(power, 1e-20))


print(f"=== {label}: {sr} Hz, {start}-{end} s ({(b - a) / sr:.1f} s), peak {db(float(np.abs(mid).max()) ** 2):.1f} dBFS ===")

# ---- 1. Spectral balance ---------------------------------------------------------------
freqs, psd = signal.welch(mid, sr, nperseg=8192)
total = np.trapezoid(psd, freqs)
bands = [(20, 80), (80, 150), (150, 300), (300, 600), (600, 1200), (1200, 2500),
         (2500, 5000), (5000, 8000), (8000, 11000), (11000, 14000), (14000, 16000), (16000, 20000)]


def band(lo, hi):
    m = (freqs >= lo) & (freqs < hi)
    return float(db(np.trapezoid(psd[m], freqs[m]) / total))


print("energy by band, dB of the total:")
print("  " + "   ".join(f"{lo}-{hi}:{band(lo, hi):.1f}" for lo, hi in bands))
centroid = float(np.sum(freqs * psd) / np.sum(psd))
fit = (freqs >= 300) & (freqs <= 8000)
slope = float(np.polyfit(np.log2(freqs[fit]), 10 * np.log10(psd[fit] + 1e-20), 1)[0])
print(f"centroid {centroid:.0f} Hz   tilt {slope:+.1f} dB/octave over 300-8000 Hz")

# ---- 2. Harmonic make-up of held notes -------------------------------------------------
n = 4096
hop = 1024
window = np.hanning(n)
frames = np.lib.stride_tricks.sliding_window_view(mid, n)[::hop]
power = np.abs(np.fft.rfft(frames * window, axis=1)) ** 2
bins = np.fft.rfftfreq(n, 1 / sr)
bin_width = bins[1] - bins[0]

# The fundamental by harmonic summation over the guitar's range.
candidates = 55 * 2 ** (np.arange(0, 127) / 12)
sums = np.zeros((len(frames), len(candidates)))

for j, f0 in enumerate(candidates):
    for harmonic in range(2, 13):
        centre = int(round(harmonic * f0 / bin_width))
        if centre + 1 < power.shape[1]:
            sums[:, j] += power[:, centre - 1:centre + 2].max(axis=1)

best = candidates[sums.argmax(axis=1)]
levels = np.full((len(frames), 40), np.nan)
confidence = np.zeros(len(frames))

for i, f0 in enumerate(best):
    harmonic_power = np.zeros(40)

    for h in range(1, 41):
        centre = h * f0 / bin_width
        low, high = int(np.floor(centre - 1.5)), int(np.ceil(centre + 1.5)) + 1

        if high >= power.shape[1]:
            break

        harmonic_power[h - 1] = power[i, low:high].max()

    floor = int(f0 * 0.5 / bin_width)
    ceiling = min(power.shape[1], int(12000 / bin_width))
    confidence[i] = harmonic_power.sum() / (power[i, floor:ceiling].sum() + 1e-20)
    levels[i] = 10 * np.log10(harmonic_power / (harmonic_power[0] + 1e-20) + 1e-12)

# Held notes: one pitch alone, steady for three windows in a row (about 100 ms).
steady = np.zeros(len(frames), dtype=bool)

for i in range(1, len(frames) - 1):
    same = abs(np.log(best[i - 1] / best[i])) < 0.004 and abs(np.log(best[i + 1] / best[i])) < 0.004
    steady[i] = same and confidence[i] > 0.7 and confidence[i - 1] > 0.7 and confidence[i + 1] > 0.7

held = levels[steady]
notes = best[steady]
names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]

if len(held):
    median = np.nanmedian(held, axis=0)
    low_even = np.nanmean(median[[1, 3, 5]])
    low_odd = np.nanmean(median[[2, 4, 6]])
    print(f"\nheld notes: {len(held)} windows; most common pitches " +
          ", ".join(f"{names[int(round(12 * np.log2(f / 55))) % 12]}{int(round(12 * np.log2(f / 55))) // 12 + 1}" for f in sorted(set(np.round(notes, 1)))[:0]) or
          f"{names[int(round(12 * np.log2(np.median(notes) / 55))) % 12]}{int(round(12 * np.log2(np.median(notes) / 55))) // 12 + 1} (median)")
    print("harmonics 1-20, median dB relative to the fundamental:")
    print("  " + "  ".join(f"{v:+.0f}" for v in median[:20]))
    print("harmonics 21-40:")
    print("  " + "  ".join(f"{v:+.0f}" for v in median[20:]))
    print(f"2/4/6 average {low_even:+.1f} dB, 3/5/7 average {low_odd:+.1f} dB")
else:
    print("\nheld notes: none found")

# ---- 3. Attack and decay ----------------------------------------------------------------
low = signal.sosfiltfilt(signal.butter(4, 900, "low", fs=sr, output="sos"), mid)
width = int(sr * 0.002)
env = np.sqrt(np.convolve(low ** 2, np.ones(width) / width, mode="same"))
env_db = 20 * np.log10(env + 1e-9)
step = int(sr * 0.004)
rise = np.zeros_like(env_db)
rise[step:] = env_db[step:] - env_db[:-step]
onsets, _ = signal.find_peaks(rise, height=6, distance=int(sr * 0.08))

peaks, rises, decays = [], [], []

for k, onset in enumerate(onsets):
    first = max(0, onset - 2 * step)
    window_end = onset + int(sr * 0.06)
    peak_at = first + int(np.argmax(env_db[first:window_end]))
    peak = env_db[peak_at]
    back = env_db[max(0, peak_at - int(sr * 0.04)):peak_at]
    below = np.nonzero(back < peak - 12)[0]
    rise_ms = (len(back) - below[-1]) / sr * 1000 if len(below) else np.nan

    if k + 1 < len(onsets) and onsets[k + 1] < peak_at + int(sr * 0.26):
        continue   # another note lands too soon to see the decay

    level = [float(env_db[min(len(env_db) - 1, peak_at + int(sr * t))]) - peak for t in (0.05, 0.1, 0.15, 0.2, 0.25)]
    peaks.append(peak)
    rises.append(rise_ms)
    decays.append(level)

print(f"\nattacks: {len(onsets)} in the span; {len(decays)} with a clear 250 ms afterwards")

if decays:
    decays = np.array(decays)
    clean_rises = [r for r in rises if np.isfinite(r)]
    if clean_rises:
        print("rise time to the peak (median): {:.1f} ms".format(float(np.median(clean_rises))))
    else:
        print("rise time to the peak: no attack rose a clean 12 dB")
    print("level after the peak, median dB: " +
          "  ".join(f"{t * 1000:.0f} ms {np.median(decays[:, i]):+.1f}" for i, t in enumerate((0.05, 0.1, 0.15, 0.2, 0.25))))

# ---- 4. Dynamics -----------------------------------------------------------------------
short = np.lib.stride_tricks.sliding_window_view(mid, int(sr * 0.005))[::int(sr * 0.0025)]
short_db = 20 * np.log10(np.sqrt((short ** 2).mean(axis=1)) + 1e-9)
playing = short_db[short_db > np.percentile(short_db, 40)]
pct = np.percentile(playing, [5, 25, 50, 75, 95])
print(f"\nplaying-level spread (5 ms windows): 5% {pct[0]:.1f}  25% {pct[1]:.1f}  50% {pct[2]:.1f}  75% {pct[3]:.1f}  95% {pct[4]:.1f} dBFS  "
      f"-> 95%-5% = {pct[4] - pct[0]:.1f} dB")

# ---- 5. Stereo and echoes --------------------------------------------------------------
if stereo.shape[1] > 1:
    left, right = stereo[:, 0], stereo[:, 1]
    lags = np.arange(-int(sr * 0.6), int(sr * 0.6) + 1, 48)
    corr = np.array([np.dot(left[max(0, -lag):len(left) - max(0, lag)], right[max(0, lag):len(right) - max(0, -lag)])
                     / (np.linalg.norm(left) * np.linalg.norm(right)) for lag in lags])
    lag = int(lags[np.argmax(corr)])
    print(f"\nstereo: best left/right match at {lag / sr * 1000:+.1f} ms with correlation {corr.max():.2f}")

env5 = np.sqrt(np.convolve(mid ** 2, np.ones(int(sr * 0.005)) / int(sr * 0.005), mode="same"))[::int(sr * 0.005)]
env5 = env5 - env5.mean()
ac = np.correlate(env5, env5, mode="full")[len(env5) - 1:]
ac = ac / (ac[0] + 1e-20)
lag_ms = np.arange(len(ac)) * 5
windowed = (lag_ms >= 30) & (lag_ms <= 1500)
echo_peaks, props = signal.find_peaks(ac * windowed, prominence=0.02)
top = sorted(echo_peaks, key=lambda i: -ac[i])[:6]
print("echoes (envelope repeats): " + ", ".join(f"{lag_ms[i]:.0f} ms {ac[i]:.2f}" for i in sorted(top)) if top else "echoes: none stand out")

# ---- 6. Attack brightness ---------------------------------------------------------------
bright = signal.sosfiltfilt(signal.butter(4, [5000, 12000], "band", fs=sr, output="sos"), mid)
benv = np.sqrt(np.convolve(bright ** 2, np.ones(width) / width, mode="same"))
ratios = []

for onset in onsets[:4000]:
    t = onset + int(sr * 0.012)
    sustain_at = onset + int(sr * 0.06)
    if sustain_at + int(sr * 0.03) < len(mid):
        strike = np.mean(benv[onset:onset + int(sr * 0.025)] ** 2)
        sustain = np.mean(benv[sustain_at:sustain_at + int(sr * 0.03)] ** 2)
        strike_all = np.mean(env[onset:onset + int(sr * 0.025)] ** 2)
        sustain_all = np.mean(env[sustain_at:sustain_at + int(sr * 0.03)] ** 2)
        if sustain > 0 and sustain_all > 0:
            ratios.append(db(strike / sustain) - db(strike_all / sustain_all))

if ratios:
    print(f"attack brightness: the strike has {np.median(ratios):+.1f} dB more 5-12 kHz (relative to the body) than what follows")
