"""Works out the drive channel's make-up gain table from the calibration
tool's measurements.

The channel squashes a loud sine earlier in the knob than a picked note, so
a make-up curve that holds the picked note level for one input can dip for the
other. This starts from a straight line for a hard-picked note, then walks
down from the top of the knob and caps each point so that neither input can
fall from one step to the next.

    python -I tools/voicing/makeup.py <calib.txt> Source/dsp/AmpDSP.h [dB of rise from gain 0 to 1]

Prints the table to paste into DriveChannel::makeup(). Run it again on a new
calibration afterwards: it should reproduce itself.
"""
import pathlib
import re
import sys


def read_header(path):
    """The make-up table currently in the header: one point every 0.05 of the knob."""
    text = pathlib.Path(path).read_text(encoding="utf-8")
    db = re.search(r"constexpr float dB\[\] = \{([^}]*)\}", text).group(1)
    values = [float(v.rstrip("f")) for v in re.findall(r"[-\d.]+f", db)]
    return [(0.05 * i, v) for i, v in enumerate(values)]


def interpolate(points, x):
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        if x <= x1:
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return points[-1][1]


def main():
    rows = [line.split() for line in pathlib.Path(sys.argv[1]).read_text().splitlines() if line[:1].isdigit()]
    gains = [float(r[1]) for r in rows]
    pluck = [float(r[3]) for r in rows]
    sine = [float(r[6]) for r in rows]
    rise = float(sys.argv[3]) if len(sys.argv) > 3 else 9.0
    margin = 0.25
    current = read_header(sys.argv[2])
    raw_pluck = [level - interpolate(current, g) for level, g in zip(pluck, gains)]
    raw_sine = [level - interpolate(current, g) for level, g in zip(sine, gains)]

    # A straight line for the picked note, from `rise` dB down at 0 to its own top at 1.
    makeup = [raw_pluck[-1] - rise * (1.0 - g) - raw for g, raw in zip(gains, raw_pluck)]

    # Cap each point, walking down, so both inputs keep rising from step to step.
    makeup[-1] = 0.0
    for i in range(len(gains) - 2, -1, -1):
        least_rise = min(raw_pluck[i + 1] - raw_pluck[i], raw_sine[i + 1] - raw_sine[i])
        makeup[i] = min(makeup[i], makeup[i + 1] + least_rise - margin)

    makeup = [round(m, 1) for m in makeup]
    print("  gain | make-up dB | picked note dB | sine dB | step, picked | step, sine")
    for i, g in enumerate(gains):
        note = raw_pluck[i] + makeup[i]
        tone = raw_sine[i] + makeup[i]
        step_note = "" if i == 0 else f"{note - raw_pluck[i - 1] - makeup[i - 1]:+5.2f}"
        step_sine = "" if i == 0 else f"{tone - raw_sine[i - 1] - makeup[i - 1]:+5.2f}"
        print(f"  {g:4.2f} | {makeup[i]:10.1f} | {note:14.2f} | {tone:7.2f} | {step_note:>12} | {step_sine:>10}")

    print("\n        constexpr float dB[] = {" + ", ".join(f"{m:.1f}f" for m in makeup) + "};")


if __name__ == "__main__":
    main()
