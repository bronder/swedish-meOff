"""Fine spectrum of part of an audio file, in narrow bands, to tell a real
roll-off from a codec's band limit.

    python -I spectrum.py <wav> <start seconds> <length seconds> [low Hz] [high Hz]
"""
import sys

import numpy as np
import soundfile as sf


def main():
    path, start, length = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    low = float(sys.argv[4]) if len(sys.argv) > 4 else 100.0
    high = float(sys.argv[5]) if len(sys.argv) > 5 else 16000.0

    audio, rate = sf.read(path, dtype="float64", always_2d=True)
    mono = audio[:, :2].mean(axis=1) if audio.shape[1] > 1 else audio[:, 0]
    segment = mono[int(start * rate):int((start + length) * rate)]
    spectrum = np.abs(np.fft.rfft(segment * np.hanning(len(segment)))) ** 2
    frequencies = np.fft.rfftfreq(len(segment), 1.0 / rate)

    edges = low * 2.0 ** (np.arange(0.0, np.log2(high / low) + 1e-9, 1.0 / 12.0))
    edges = np.append(edges, edges[-1] * 2.0 ** (1.0 / 12.0))
    print(f"{path}: {length:.2f} s from {start:.2f} s, 1/12-octave bands, dB re loudest band")
    print("   Hz      dB     Hz      dB     Hz      dB     Hz      dB")

    rows = []
    for centre, lo, hi in zip(np.sqrt(edges[:-1] * edges[1:]), edges[:-1], edges[1:]):
        band = spectrum[(frequencies >= lo) & (frequencies < hi)]
        rows.append((centre, 10.0 * np.log10(band.mean() / band.size + 1e-20)))

    top = max(level for _, level in rows)
    for i in range(0, len(rows), 4):
        print("".join(f"{centre:8.0f} {level - top:7.1f}  " for centre, level in rows[i:i + 4]))

    # Where the spectrum stops falling: the first band above 2 kHz from which
    # ten bands on stay within 6 dB of each other.
    levels = np.array([level for _, level in rows])
    centres = np.array([centre for centre, _ in rows])
    for i in range(len(rows)):
        if centres[i] > 2000.0 and i + 10 <= len(rows) and np.ptp(levels[i:i + 10]) < 6.0:
            print(f"flat from about {centres[i]:.0f} Hz at {levels[i] - top:.0f} dB down")
            break


if __name__ == "__main__":
    main()
