NAMES = "eBGDAE"
def _bend(a): return "½" if a <= 1.25 else "full" if a <= 2.25 else "1½" if a <= 3.25 else str(a)
def cell(n, mark_guess=True):
    pre = post = ""; core = str(n["fret"]); T = n.get("tech") or []
    for t in T:
        k = t["type"]
        if k == "bend": post += "b" + _bend(t["semis"]) + ("r" if t.get("release") else "")
        elif k == "vibrato": post += "~"
        elif k == "slide":
            f0 = n["fret"] - t["semis"]; pre = (str(f0) if 0 <= f0 != n["fret"] else "") + ("/" if t["semis"] > 0 else "\\")
        elif k == "slide_in": pre = "\\" if t.get("dir") == "down" else "/"
        elif k == "slide_out": post += "/" if t.get("dir") == "up" else "\\"
        elif k == "hammer": pre = "h"
        elif k == "pull": pre = "p"
        elif k == "tap": pre = "t"
        elif k == "palm_mute": post += "PM"
        elif k == "trill": post += "tr" + str(t.get("fret2", ""))
        elif k == "harmonic": core = "<" + core + ">"
    if any(t["type"] == "dead" for t in T): core = "x"
    return pre + core + ("" if n.get("decided") or n.get("edited") or not mark_guess else "?") + post
def text_tab(notes, per=10, mark_guess=True):
    notes = [n for n in notes if not n.get("hidden")]; lines = []
    for s0 in range(0, len(notes), per):
        seg = notes[s0:s0 + per]; lines.append(f"[{s0 // per + 1}] notes {s0 + 1}-{s0 + len(seg)} from {seg[0]['start']:.1f}s" + ("   (? = not sure, h hammer, p pull-off, / \\ slide, b bend, ~ vibrato, <n> harmonic, x dead, t tap, PM palm mute, tr trill)" if s0 == 0 else ""))
        cells = [cell(n, mark_guess) for n in seg]; w = max(len(c) for c in cells) + 1
        for st in (5, 4, 3, 2, 1, 0):
            lines.append(NAMES[5 - st] + "|" + "".join((cells[j] if n["string"] == st else "").ljust(w, "-") for j, n in enumerate(seg)) + "|")
        lines.append("")
    return "\n".join(lines)
