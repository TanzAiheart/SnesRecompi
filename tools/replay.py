#!/usr/bin/env python3
"""Play a bug again on two builds and say where they part (docs/PLAYTEST_MARKS.md).

  replay.py WHAT --old OLD.exe --new NEW.exe --rom ROM --to FOLDER
  replay.py WHAT --new GAME.exe ...           one build: its pictures, and whether it follows the recording
  replay.py WHAT --new GAME.exe --middle ...  one build in 4:3 and wide: is the middle of the wide picture the console's?

WHAT is a mark (mark-*.zip), a player's problem report (report-*.zip) or a save state (.sav; --inputs FILE --before N for its
buttons). The buttons are played, not a film, so the report that shows the bug in the old build is also the test of the fix in the
new one. Released builds work too. No window, no sound; the two runs go side by side.

FOLDER gets old/ and new/ (pictures, log), compare.png (the old picture above the new one, where they part most) and result.json.
It holds game data: keep it out of git. Needs Pillow.

The last line is the answer:
  only the picture differs     the game did the same on every frame: a change of the drawing and of nothing else
  the game parts at frame N    from there the buttons may no longer fit; what comes long after proves nothing
  nothing differs              the bug is not in these seconds, or both builds have it
"""
import argparse, bisect, csv, json, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path: sys.path.insert(0, str(HERE))
import open_report  # noqa: E402

QUIET = dict(SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy", SDL_XINPUT_ENABLED="0", SDL_JOYSTICK_HIDAPI="0",
             SDL_JOYSTICK_RAWINPUT="0", SDL_JOYSTICK_DIRECTINPUT="0", SDL_JOYSTICK_WGI="0", SDL_JOYSTICK_GAMEINPUT="0")
CHANGE = re.compile(r'\{"f":(\d+),"adr":"0x(\w+)","old":"0x(\w+)","val":"0x(\w+)"\}')


class Title:
    """What differs from game to game: a small JSON file (docs/PLAYTEST_MARKS.md), or nothing."""

    def __init__(self, path=None):
        t = json.loads(Path(path).read_text(encoding="utf-8")) if path else {}
        self.settings, self.prefix = self.keys(t.get("settings", {})), t.get("env_prefix")
        self.shapes = {"4:3": (256, {("Graphics", "Widescreen"): "0"}), "wide": (None, {("Graphics", "Widescreen"): "1"})}
        self.shapes.update({k: (v.get("width"), self.keys(v.get("settings", {}))) for k, v in t.get("shapes", {}).items()})
        self.dull = [(int(a, 16), int(b, 16)) for a, b in t.get("scratch", [])]
        self.names = []
        if t.get("names"):
            for line in (Path(path).parent / t["names"]).read_text(encoding="utf-8").splitlines():
                if line and line[0] != "#":
                    at, size, name = line.split(" ", 2)
                    self.names.append((int(at, 16), int(size, 16), name))
            self.names.sort()

    @staticmethod
    def keys(d):
        return {tuple(k.split(".", 1)): str(v) for k, v in d.items()}

    def called(self, at):
        i = bisect.bisect(self.names, (at, 1 << 30, "")) - 1
        if i >= 0 and at < self.names[i][0] + self.names[i][1]:
            return self.names[i][2] + (f"+{at - self.names[i][0]:X}" if at > self.names[i][0] else "")
        return f"${at:04X}"

    def told(self, change, most=12):
        keep = [(at, v) for at, v in sorted(change.items()) if not any(a <= at < b for a, b in self.dull)]
        s = ", ".join(f"{self.called(at)} {o}>{n}" for at, (o, n) in keep[:most])
        return s + (f" and {len(keep) - most} more" if len(keep) > most else "") if s else "nothing in $0000-$1FFF"


def picture_width(png):
    return int.from_bytes(png.read_bytes()[16:20], "big") if png.is_file() else 0


def resolve(what, work, before=0, inputs=None):
    """The start, the buttons and the recording's own memory checks: {frame: CRC32}."""
    if what.suffix.lower() != ".zip":
        return {"state": what, "before": before, "inputs": inputs, "said": "", "recorded": {}, "width": 0, "settings": None}
    box = work / "report"
    info = open_report.unpack(what, box)
    note = what.with_suffix(".txt")          # a mark's note is written after its zip
    said = note.read_text(encoding="utf-8-sig", errors="replace") if note.is_file() else info.get("note", "")
    job = {"said": "".join(c for c in said if c == "\n" or c.isprintable()).strip(), "width": picture_width(box / "picture.png"),
           "settings": box / "settings.txt" if (box / "settings.txt").is_file() else None, "recorded": {}}
    n = int(info.get("before_frames") or 0)
    if not n: return dict(job, state=box / "state.sav", before=0, inputs=None)
    if (box / "hashes.txt").is_file():
        for line in (box / "hashes.txt").read_text().splitlines():
            w = line.split()
            if len(w) == 2 and w[0].isdigit(): job["recorded"][int(w[0])] = w[1]
    job["recorded"][n] = info.get("wram_crc32", "")
    return dict(job, state=box / "before.sav", before=n, inputs=box / "inputs.txt")


def play(a, title, name, exe, job, size, work, extra=()):
    """One hidden run; {frame: CRC32 of work RAM}."""
    out, data = work / name, work / name / "run"
    data.mkdir(parents=True)
    # One dot of the capture is one dot of the game.
    forced = {**open_report.HIDDEN, ("Graphics", "IgnoreAspectRatio"): "1", **title.settings, **dict(extra)}
    text = job["settings"].read_text(encoding="utf-8", errors="replace") if job.get("settings") else ""
    (data / "config.ini").write_text(open_report.settings(text, forced), encoding="utf-8")
    last = job["before"] + a.after * 60
    cmd = [str(exe), "--no-launcher", "--unpaced", "--data-dir", str(data), "--config", str(data / "config.ini"), "--rom", str(a.rom),
           "--load-state", str(job["state"]), "--exit-at-frame", str(last), "--capture-out", str(out), "--capture-size", "%dx224" % size,
           "--capture-from", str(max(1, job["before"] - a.back * 60)), "--capture-to", str(last), "--capture-every", str(a.every)]
    if job["inputs"]: cmd += ["--input-script", str(job["inputs"])]
    drop = ("SNESRECOMP_",) + ((title.prefix + "_",) if title.prefix else ())
    env = {k: v for k, v in os.environ.items() if not k.startswith(drop)}
    env.update(QUIET, SNESRECOMP_STATE_TRACE=str(out / "frames.csv"), SNESRECOMP_WRAM_TRACE_FILE=str(out / "memory.jsonl"))
    with open(out / "game.log", "w") as log:
        r = subprocess.run(cmd, cwd=exe.parent, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=a.timeout,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0) | getattr(subprocess, "BELOW_NORMAL_PRIORITY_CLASS", 0))
    if r.returncode or not (out / "frames.csv").is_file():
        raise SystemExit(f"{name}: the game stopped with code {r.returncode}; see {out / 'game.log'}")
    with open(out / "frames.csv") as f: return {int(x[0]): x[1] for x in csv.reader(f) if x and x[0].isdigit()}


def follows(recorded, run):
    """The first check after which the run never matches the recording again; 0: it follows to the end; None: nothing to compare.
    Left-over bytes on a stack can differ for a while and be gone again: only what lasts counts."""
    both = [f for f in sorted(recorded) if f in run]
    if not both: return None
    last = max((i for i, f in enumerate(both) if int(run[f], 16) == int(recorded[f], 16)), default=-1)
    return both[last + 1] if last + 1 < len(both) else 0


def changes(path, frame):
    """What the game changed in $0000-$1FFF on one frame."""
    t = {}
    if path.is_file():
        with open(path) as f:
            for line in f:
                m = CHANGE.match(line)
                if m and int(m[1]) == frame: t[int(m[2], 16)] = (m[3], m[4])
    return t


def pictures(old, new):
    """[(frame, box, dots)] where two folders of pictures differ. Of unequal widths the middle is compared."""
    from PIL import Image, ImageChops
    out = []
    for p in sorted(new.glob("frame_*.png")):
        q = old / p.name
        if not q.exists(): continue
        x, y = Image.open(q).convert("RGB"), Image.open(p).convert("RGB")
        if x.size != y.size and x.height == y.height:
            w = min(x.width, y.width)
            x, y = (i.crop(((i.width - w) // 2, 0, (i.width - w) // 2 + w, i.height)) for i in (x, y))
        d = ImageChops.difference(x, y) if x.size == y.size else y
        box = d.getbbox()
        if box:
            r, g, b = d.split()
            out.append((int(p.stem[6:]), box, sum(ImageChops.lighter(ImageChops.lighter(r, g), b).histogram()[1:])))
    return out


def show(old, new, frame, to):
    from PIL import Image
    im = [Image.open(d / f"frame_{frame:06d}.png").convert("RGB") for d in (old, new)]
    s = Image.new("RGB", (max(i.width for i in im), im[0].height + im[1].height + 8), (255, 0, 255))
    s.paste(im[0], ((s.width - im[0].width) // 2, 0)); s.paste(im[1], ((s.width - im[1].width) // 2, im[0].height + 8)); s.save(to)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    path = lambda p: Path(p).resolve()
    ap.add_argument("what", type=path); ap.add_argument("--old", type=path); ap.add_argument("--new", type=path, required=True)
    ap.add_argument("--rom", type=path, required=True); ap.add_argument("--to", type=path, required=True)
    ap.add_argument("--title", type=path, help="the game's own names, settings and picture shapes (JSON)")
    ap.add_argument("--after", type=int, default=5, help="seconds after the moment; the buttons held there stay held")
    ap.add_argument("--back", type=int, default=10, help="seconds of pictures before the moment (memory is compared from the start)")
    ap.add_argument("--every", type=int, default=4, help="a picture every so many frames")
    ap.add_argument("--shape", help="another picture shape than the player's: 4:3, wide, or one of --title's")
    ap.add_argument("--middle", nargs="?", const="wide", help="compare the build's own 4:3 with the middle of this shape (default: wide)")
    ap.add_argument("--width", type=int, help="game pixels across, when the report has no picture to tell")
    ap.add_argument("--inputs", type=path); ap.add_argument("--before", type=int, default=0, help="frames from a plain state to the moment")
    ap.add_argument("--timeout", type=float, default=300)
    a = ap.parse_args()
    if a.to.exists() and any(a.to.iterdir()): raise SystemExit(f"{a.to} is not empty")
    title = Title(a.title)
    for s in filter(None, (a.shape, a.middle)):
        if s not in title.shapes: raise SystemExit(f"no shape {s!r}; there are: {', '.join(title.shapes)}")
    a.to.mkdir(parents=True, exist_ok=True)
    sys.stdout.reconfigure(errors="replace")
    job = resolve(a.what, a.to, a.before, a.inputs)
    if job["said"]: print("said: " + job["said"].splitlines()[0][:300])
    print(f"{job['before']} frames before the moment, {a.after * 60} after")

    def size(shape):
        w = title.shapes[shape][0] if shape else None
        w = w or a.width or job["width"]
        if shape == "wide" and w <= 256: raise SystemExit("how wide is the wide picture? Give --width, or a shape of --title")
        return w or 256
    if a.middle: a.old = a.new
    builds = [(n, e) for n, e in (("old", a.old), ("new", a.new)) if e]
    shapes = {"old": "4:3", "new": a.middle} if a.middle else {n: a.shape for n, _ in builds}
    with ThreadPoolExecutor(2) as pool:
        runs = dict(zip([n for n, _ in builds], pool.map(
            lambda b: play(a, title, b[0], b[1], job, size(shapes[b[0]]), a.to, title.shapes[shapes[b[0]]][1].items() if shapes[b[0]] else ()), builds)))
    result = {"what": a.what.name, "moment": job["before"], "frames": len(runs["new"])}
    for n, _ in builds:
        left = follows(job["recorded"], runs[n])
        if left is None: continue
        result.setdefault("leaves_recording_at", {})[n] = left
        print(f"{n}: " + ("plays as recorded" if not left else f"leaves the recording at frame {left}, {(job['before'] - left) / 60:.0f} s before the moment"))
    answer = ""
    if a.old:
        pics = pictures(a.to / "old", a.to / "new")
        total = len(list((a.to / "new").glob("frame_*.png")))
        result["pictures"] = pics
        parts = next((f for f in sorted(runs["new"]) if runs["old"].get(f) != runs["new"][f]), None)
        result["memory_parts"] = parts
        if a.middle:
            print(f"old is 4:3 here, new is {a.middle}; only the middle 256 dots are compared")
            answer = f"the middle differs on {len(pics)} of {total} pictures" if pics else f"the middle is the console's own on all {total} pictures"
        else:
            answer = "nothing differs" if parts is None and not pics else "only the picture differs" if parts is None else f"the game parts at frame {parts}"
        if parts is None: print(f"the game: the same on all {len(runs['new'])} frames")
        else:
            print(f"the game parts at frame {parts} ({(parts - job['before']) / 60:+.1f} s from the moment)")
            for n in ("old", "new"): print(f"  {n}: " + title.told(changes(a.to / n / "memory.jsonl", parts)))
        if pics:
            worst = max(pics, key=lambda p: p[2])
            show(a.to / "old", a.to / "new", worst[0], a.to / "compare.png")
            box = [f(p[1][i] for p in pics) for i, f in enumerate((min, min, max, max))]
            print(f"the picture: differs on {len(pics)} of {total}, first at frame {pics[0][0]}, inside x {box[0]}-{box[2]}, y {box[1]}-{box[3]}")
            print(f"  look at {a.to / 'compare.png'} (old above new, frame {worst[0]}, {worst[2]} dots)")
        else: print("the picture: the same")
        print("ANSWER " + answer)
    for n, _ in builds:
        (a.to / n / "memory.jsonl").unlink(missing_ok=True)
        shutil.rmtree(a.to / n / "run", ignore_errors=True)
    (a.to / "result.json").write_text(json.dumps(dict(result, answer=answer), indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()
