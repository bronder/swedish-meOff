NAMES = "eBGDAE"
def text_tab(notes, per=10, mark_guess=True):
    lines = []
    for s0 in range(0, len(notes), per):
        seg = notes[s0:s0 + per]; lines.append(f"[{s0 // per + 1}] notes {s0 + 1}-{s0 + len(seg)} from {seg[0]['start']:.1f}s" + ("   (? = not sure)" if s0 == 0 else ""))
        for st in (5, 4, 3, 2, 1, 0):
            cells = []
            for n in seg:
                t = (str(n["fret"]) + ("" if n.get("decided") or n.get("edited") or not mark_guess else "?")) if n["string"] == st else ""
                cells.append(t.ljust(4, "-"))
            lines.append(NAMES[5 - st] + "|" + "".join(cells) + "|")
        lines.append("")
    return "\n".join(lines)
