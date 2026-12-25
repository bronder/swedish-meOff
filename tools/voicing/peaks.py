"""Checks whether the harmonics of a held note are real spectral peaks.

For each harmonic it reports the loudest bin near the expected frequency, the
energy summed tightly around it, and the level of the gaps between harmonics.
A harmonic that sits at the gap level is not a harmonic, just noise.

    python -I peaks.py <wav> <fundamental Hz> <start seconds> <window seconds> [harmonics]
"""
import sys

import numpy as np
import soundfile as sf


def main():
    path, f0, start, seconds = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4])
    count = int(sys.argv[5]) if len(sys.argv) > 5 else 20

    audio, rate = sf.read(path, dtype="float64", always_2d=True)
    mono = audio[:, :2].mean(axis=1) if audio.shape[1] > 1 else audio[:, 0]
    segment = mono[int(start * rate):int((start + seconds) * rate)]
    n = 1 << 16
    power = np.abs(np.fft.rfft(segment * np.hanning(len(segment)), n)) ** 2
    frequencies = np.fft.rfftfreq(n, 1.0 / rate)
    bin_hz = rate / n
    top = power.max()

    print(f"{path}: f0 {f0:.1f} Hz, {seconds:.2f} s from {start:.2f} s, bin {bin_hz:.2f} Hz, dB re loudest bin")
    print("  h    Hz    peak dB   at Hz    tight dB    gap dB   peak-gap")

    for h in range(1, count + 1):
        expected = h * f0
        wide = (frequencies >= expected * 0.988) & (frequencies <= expected * 1.012)
        tight = (frequencies >= expected * 0.994) & (frequencies <= expected * 1.006)
        gap = (frequencies >= expected * 1.2) & (frequencies <= expected * 1.8)
        peak_index = np.argmax(np.where(wide, power, 0.0))
        peak = 10.0 * np.log10(power[peak_index] / top + 1e-20)
        tight_db = 10.0 * np.log10(power[tight].sum() / top + 1e-20)
        gap_db = 10.0 * np.log10(power[gap].mean() / top + 1e-20)
        print(f"{h:3d} {expected:7.1f} {peak:9.1f} {frequencies[peak_index]:7.1f} {tight_db:10.1f} {gap_db:9.1f} {peak - gap_db:10.1f}")


if __name__ == "__main__":
    main()
