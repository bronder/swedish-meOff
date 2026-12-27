"""Local tab viewer: plays a take's video with the tab in time and lets you correct a note's string and fret.
   python tabviewer.py --video take.mp4 --clean "take (clean guitar).wav"
Everything stays on this PC: the page is served from localhost and nothing is uploaded."""
import argparse, json, os, re, sys, threading, time, webbrowser, traceback
from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
import cv2, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from vt import audio, hands as vhands, register, fusion, textab, technique, ideas
from vt.geometry import Calib

class Job:
    def __init__(self, a):
        self.video, self.clean = os.path.abspath(a.video), os.path.abspath(a.clean) if a.clean else None
        name = os.path.splitext(os.path.basename(self.video))[0]
        self.work = os.path.abspath(a.work) if a.work else os.path.join(os.path.expanduser("~"), "AmpSim", "TabWork", name)
        os.makedirs(self.work, exist_ok=True); self.model = os.path.join(HERE, "models", "hand_landmarker.task")
        cap = cv2.VideoCapture(self.video); self.fps = cap.get(cv2.CAP_PROP_FPS) or 30.0; self.size = [int(cap.get(3)), int(cap.get(4))]
        self.nframes = int(cap.get(cv2.CAP_PROP_FRAME_COUNT)); cap.release(); self.lag = a.lag
        self.lock = threading.Lock(); self.status = {"stage": "starting", "text": "Starting…", "progress": 0.0}; self.busy = False
        self.notes = self._load("notes.json"); self.hands = self._load("hands.json"); self.reg = self._load("reg.json")
        self.calib = None; c = self._load("calib.json")
        if c: self.calib = Calib(c["pts"], c["ref_time"], c.get("fan_fret"))
        self.result = self._load("result.json"); self.tech = self._load("tech.json"); self.extra = self._load("extra_notes.json") or []; self.corr = self._load("corrections.json") or {}
    def p(self, n): return os.path.join(self.work, n)
    def _load(self, n):
        try: return json.load(open(self.p(n)))
        except Exception: return None
    def _save(self, n, o): json.dump(o, open(self.p(n), "w"))
    def set(self, stage, text, prog=0.0):
        with self.lock: self.status = {"stage": stage, "text": text, "progress": prog}
    def start(self):
        if self.busy: return
        self.busy = True; threading.Thread(target=self._run, daemon=True).start()
    def _run(self):
        try:
            if self.notes is None:
                if not self.clean: raise RuntimeError("No clean guitar WAV was given.")
                self.set("audio", "Finding the notes in the clean guitar sound…", 0.1); self.notes = audio.run(self.clean); self._save("notes.json", self.notes)
            if self.hands is None:
                if not os.path.exists(self.model): raise RuntimeError("The hand model is missing: run setup.ps1 first.")
                self.set("hands", "Finding your hands in the video…", 0.0)
                h = vhands.run(self.video, self.model, lambda f, n: self.set("hands", f"Finding your hands in the video… {f}/{n}", f / max(n, 1)))
                self.hands = h["frames"]; self._save("hands.json", self.hands)
            if self.calib is None:
                self.set("mark", "Waiting: mark the neck (button above the video).", 1.0)
            else:
                if self.reg is None:
                    self.set("track", "Following the guitar through the video…", 0.0)
                    self.reg = register.run(self.video, self.calib, self.hands, lambda f, n: self.set("track", f"Following the guitar through the video… {f}/{n}", f / max(n, 1)))
                    self._save("reg.json", self.reg)
                f = fusion.Fuser(self.calib, self.hands, self.reg, self.fps, self.size, self.lag); notes = self.notes; self.fuser = f
                if self.clean:
                    self.set("tech", "Measuring bends, vibrato and slides from the pitch…", 0.85)
                    import soundfile as sf
                    x, sr = sf.read(self.clean); x = x if x.ndim == 1 else x.mean(1)
                    t = technique.analyze(x, sr, self.notes, f.hand_moved, ideas.IDEAS)
                    prev = None
                    for n in t:                      # a soft note found from the pitch curve alone is a hammer-on (up) or a pull-off (down) from the note before it
                        if n.get("legato") and prev is not None:
                            n["hidden"] = False; d = n["midi"] - prev["midi"]
                            if not any(q["type"] in ("hammer", "pull", "slide") for q in n["tech"]) and 0 < abs(d) <= 5: n["tech"].append({"type": "hammer" if d > 0 else "pull", "semis": int(d)})
                        if not n["hidden"]: prev = n
                    self.tech = [{k: n[k] for k in ("tech", "hidden", "picked", "conf", "midi_heard") if k in n} for n in t]; self._save("tech.json", self.tech)
                    notes = [dict(n, midi=m["midi"], tech=m["tech"], hidden=m["hidden"]) for n, m in zip(self.notes, t)]     # a bent note is fingered at the pitch it starts from
                self.set("fuse", "Choosing strings and frets from your fingers…", 0.95)
                self.result = f.run(notes); self._save("result.json", self.result)
                good = sum(1 for r in self.reg if r["A"] is not None and r["inliers"] >= 25)
                self.set("done", f"Done. The neck was followed in {good} of {len(self.reg)} frames.", 1.0)
        except Exception as e:
            traceback.print_exc(); self.set("error", f"{type(e).__name__}: {e}", 0.0)
        finally: self.busy = False
    def calibrate(self, pts, t, fan_fret=None):
        self.calib = Calib(pts, t, fan_fret); self._save("calib.json", {"pts": pts, "ref_time": t, "fan_fret": fan_fret})
        for n in ("reg.json", "result.json"):
            try: os.remove(self.p(n))
            except OSError: pass
        self.reg = None; self.result = None; self.start()
    @staticmethod
    def _plausible_tech(n):
        """Drop marks that can't be played where the note is: a bend or hammer-on on an open string, a slide of nothing or from below the nut,
        and a half-step bend that comes straight back (a wobble, not a bend)."""
        out = []
        for t in n.get("tech") or []:
            k = t["type"]
            if k == "bend" and (n["fret"] == 0 or (t["semis"] <= 0.5 and t.get("release"))): continue
            if k == "hammer" and n["fret"] == 0: continue
            if k == "slide" and (t["semis"] == 0 or n["fret"] - t["semis"] < 0): continue
            out.append(t)
        return out
    def _finger_at(self, n, base, i):
        fz = getattr(self, "fuser", None)
        if n["fret"] == 0: return dict(finger=0, fok=False)
        if fz is None: return dict(finger=-1, fok=False)
        nxt = next((m["start"] for m in base[i + 1:] if m["start"] > n["start"] + 0.01 and not m.get("hidden")), n["start"] + 0.8)
        r = fz.finger((n["string"], n["fret"]), n["start"] + 0.03, min(n["start"] + 0.8, nxt - 0.05), any(t["type"] == "bend" for t in n.get("tech", [])))
        return dict(finger=r["finger"], fok=r["fok"])
    def merged(self):
        base = self.result if self.result is not None else (fusion.audio_only(self.notes) if self.notes else [])
        out = []
        for i, n in enumerate(base):
            k = f"{n['start']:.3f}"; n = dict(n, i=i)
            if self.tech and i < len(self.tech): n.update(self.tech[i])
            c = self.corr.get(k)
            if c:
                if "string" in c:
                    moved = (c["string"], c["fret"]) != (n.get("string"), n.get("fret")); n.update(string=c["string"], fret=c["fret"], edited=True, decided=True)
                    if moved and "finger" not in c: n.update(self._finger_at(n, base, i))      # the finger that was worked out for the old place no longer applies
                if "finger" in c: n.update(finger=c["finger"], fok=True, fedited=True)
                if "tech" in c: n.update(tech=c["tech"], tedited=True)
                if "hidden" in c: n.update(hidden=c["hidden"], removed=bool(c["hidden"]) and "trill_of" not in c, trill_of=c.get("trill_of"))
                n["review"] = "confirmed" if c.get("ok") else ("edited" if any(f in c for f in ("string", "finger", "tech", "hidden")) else "")      # told apart: pressed Right / changed by hand / never looked at
            if n.get("tech") and not n.get("tedited"): n["tech"] = self._plausible_tech(n)       # only marks that came from the sound; what you set stays
            out.append(n)
        for e in self.extra:       # notes the person added by hand (the sound and camera missed them)
            out.append(dict(start=e["start"], end=e["end"], midi=e["midi"], string=e["string"], fret=e["fret"], decided=True, edited=True, added=True, tech=[], hidden=False, finger=-1, alts=[[e["string"], e["fret"], 0]], evidence="added by you", strength=0))
        out.sort(key=lambda n: n["start"])
        for i, n in enumerate(out): n["i"] = i
        return out
    def check_items(self):
        """The 'Please check' list (checklist.json, written by hand per take): each item with where it stands now. A note item is done when Scott
        pressed Right or changed anything about that note since the list was made; a listen item when he said nothing is missing or added a note there."""
        out = []
        for it in self._load("checklist.json") or []:
            it = dict(it)
            if it["kind"] == "listen":
                it["status"] = "added" if any(abs(e["start"] - it["t"]) < 0.2 for e in self.extra) else it.get("status")
            else:
                c = self.corr.get(f"{it['start']:.3f}", {}); it["status"] = "right" if c.get("ok") else ("fixed" if json.dumps(c, sort_keys=True) != it["base"] else None)
            out.append(it)
        return out
    def state(self):
        with self.lock: st = dict(self.status)
        return {"status": st, "notes": self.merged(), "calib": ({"pts": self.calib.pts, "ref_time": self.calib.ref_time, "vE": self.calib.vE, "ve": self.calib.ve, "H": self.calib.H.tolist(), "cb": self.calib.cb, "ct": self.calib.ct} if self.calib else None),
                "fps": self.fps, "size": self.size, "lag": self.lag, "busy": self.busy, "check": self.check_items()}

JOB = None
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def _send(self, code, body, ctype="application/json", extra=None):
        b = body if isinstance(body, bytes) else body.encode("utf-8"); self.send_response(code); self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(b)))
        for k, v in (extra or {}).items(): self.send_header(k, v)
        self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        path = self.path.split("?")[0]
        if path == "/": return self._send(200, open(os.path.join(HERE, "static", "index.html"), "rb").read(), "text/html; charset=utf-8")
        if path == "/api/state": return self._send(200, json.dumps(JOB.state()))
        if path == "/api/tab.txt": return self._send(200, textab.text_tab(JOB.merged()), "text/plain; charset=utf-8", {"Content-Disposition": 'attachment; filename="tab.txt"'})
        if path == "/video": return self._video()
        if path == "/api/hands": return self._send(200, json.dumps([[[[round(float(p[0]), 4), round(float(p[1]), 4)] for p in h] for h in fr] for fr in (JOB.hands or [])], separators=(",", ":")))
        if path == "/api/reg": return self._send(200, json.dumps([r["A"] for r in (JOB.reg or [])]))
        self._send(404, "not found", "text/plain")
    def _video(self):
        size = os.path.getsize(JOB.video); rng = self.headers.get("Range"); start, end = 0, size - 1
        if rng:
            m = re.match(r"bytes=(\d*)-(\d*)", rng)
            if m:
                if m.group(1): start = int(m.group(1))
                if m.group(2): end = int(m.group(2))
        end = min(end, size - 1); n = end - start + 1
        self.send_response(206 if rng else 200); self.send_header("Content-Type", "video/mp4"); self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(n))
        if rng: self.send_header("Content-Range", f"bytes {start}-{end}/{size}")
        self.end_headers()
        try:
            with open(JOB.video, "rb") as f:
                f.seek(start); left = n
                while left > 0:
                    b = f.read(min(1 << 16, left))
                    if not b: break
                    self.wfile.write(b); left -= len(b)
        except (ConnectionAbortedError, ConnectionResetError, BrokenPipeError): pass
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
        if self.path == "/api/calibrate":
            pts = body["pts"]
            if len(pts) < 4: return self._send(400, json.dumps({"error": "need at least 4 points"}))
            JOB.calibrate(pts, float(body["t"]), body.get("fan_fret")); return self._send(200, "{}")
        if self.path == "/api/correct":
            k = f"{float(body['start']):.3f}"
            c = JOB.corr.setdefault(k, {})
            for fld in body.get("clear_fields", []): c.pop(fld, None)
            if body.get("clear"): c.pop("string", None); c.pop("fret", None)
            if "string" in body and not body.get("clear"): c["string"] = int(body["string"]); c["fret"] = int(body["fret"])
            if "finger" in body: c["finger"] = int(body["finger"])
            if "tech" in body: c["tech"] = body["tech"]
            if "hidden" in body: c["hidden"] = bool(body["hidden"])
            if "ok" in body:
                if body["ok"]: c["ok"] = True
                else: c.pop("ok", None)
            if "trill_of" in body: c["trill_of"] = round(float(body["trill_of"]), 3)
            if not c: JOB.corr.pop(k, None)
            JOB._save("corrections.json", JOB.corr); return self._send(200, "{}")
        if self.path == "/api/addnote":
            OPEN = [40, 45, 50, 55, 59, 64]; st = round(float(body["start"]), 3); s_, f_ = int(body["string"]), int(body["fret"])
            JOB.extra = [e for e in JOB.extra if abs(e["start"] - st) > 0.001] + [dict(start=st, end=round(st + 0.25, 3), midi=OPEN[s_] + f_, string=s_, fret=f_)]
            JOB._save("extra_notes.json", JOB.extra); return self._send(200, "{}")
        if self.path == "/api/delnote":
            st = round(float(body["start"]), 3); was_extra = any(abs(e["start"] - st) < 0.001 for e in JOB.extra)
            JOB.extra = [e for e in JOB.extra if abs(e["start"] - st) > 0.001]; JOB._save("extra_notes.json", JOB.extra)
            if not was_extra:
                c = JOB.corr.setdefault(f"{st:.3f}", {})
                if body.get("restore"): c.pop("hidden", None)
                else: c["hidden"] = True
                if not c: JOB.corr.pop(f"{st:.3f}", None)
                JOB._save("corrections.json", JOB.corr)
            return self._send(200, "{}")
        if self.path == "/api/check":                               # a listen item: "nothing is missing here"
            items = JOB._load("checklist.json") or []
            for it in items:
                if it["id"] == body["id"] and it["kind"] == "listen":
                    if body.get("status"): it["status"] = body["status"]
                    else: it.pop("status", None)
            JOB._save("checklist.json", items); return self._send(200, "{}")
        if self.path == "/api/rerun":
            JOB.start(); return self._send(200, "{}")
        self._send(404, "{}")

def main():
    global JOB
    ap = argparse.ArgumentParser(); ap.add_argument("--video", required=True); ap.add_argument("--clean"); ap.add_argument("--work")
    ap.add_argument("--lag", type=float, default=0.05, help="seconds the picture runs behind the sound"); ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--no-browser", action="store_true"); a = ap.parse_args(); JOB = Job(a); JOB.start()
    srv = ThreadingHTTPServer(("127.0.0.1", a.port), H); url = f"http://127.0.0.1:{a.port}/"
    print("Tab viewer running at", url, "(this PC only). Press Ctrl+C to stop."); 
    if not a.no_browser: webbrowser.open(url)
    try: srv.serve_forever()
    except KeyboardInterrupt: pass
if __name__ == "__main__": main()
