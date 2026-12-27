#!/usr/bin/env python3
"""Fixed marks as checks: a bug that was fixed once is played again when its code changes (docs/PLAYTEST_MARKS.md).

  marks.py --store FOLDER --rom ROM add NAME MARK --exe FIXED.exe --covers src/a.c,src/b.c
  marks.py --store FOLDER --rom ROM run --exe NEW.exe [NAME ...]        these, or all
  marks.py --store FOLDER --rom ROM run --exe NEW.exe --since v0.5.7    only those whose files changed since that commit
  marks.py --store FOLDER list

add takes what replay.py takes and keeps it with the fixed build's pictures round the moment. Look at them once
(STORE/NAME/right) before you trust them. run plays the same buttons and compares: "right" when every picture is the same,
otherwise "CHANGED" with a picture, the kept one above the new one. A change can be meant: then add the mark again.

--covers names files as git does, from the top of the repository that --repo (default: the current folder) is in; --since also
plays the marks that cover no file. STORE holds game data: keep it out of git.
"""
import argparse, json, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path: sys.path.insert(0, str(HERE))
import replay  # noqa: E402


def play(a, box, work):
    """The kept mark on a.exe: pictures from a second before the moment to `after` seconds behind it."""
    about = json.loads((box / "about.json").read_text(encoding="utf-8"))
    inputs = box / "inputs.txt"
    job = replay.resolve(box / about["file"], work, about["before"], inputs if inputs.is_file() else None)
    title, shape = replay.Title(a.title), about["shape"]
    width = about["width"] or (title.shapes[shape][0] if shape else 0) or job["width"] or 256
    how = argparse.Namespace(rom=a.rom, after=about["after"], back=1, every=20, timeout=300)
    replay.play(how, title, "now", a.exe, job, width, work, title.shapes[shape][1].items() if shape else ())
    return sorted((work / "now").glob("frame_*.png"))


def add(a):
    box = a.store / a.name
    if a.shape and a.shape not in replay.Title(a.title).shapes: sys.exit(f"no shape {a.shape!r}")
    if a.mark.suffix.lower() not in (".zip", ".sav"): sys.exit("a mark is a .zip, or a save state .sav")
    if box in a.mark.parents: sys.exit("that mark is already in the store")
    if box.exists(): shutil.rmtree(box) if (box / "about.json").is_file() else sys.exit(f"{box} holds something else")
    box.mkdir(parents=True)
    file = "mark" + a.mark.suffix.lower()
    shutil.copy(a.mark, box / file)
    note = a.mark.with_suffix(".txt")
    if note.is_file(): shutil.copy(note, box / "mark.txt")
    if a.inputs: shutil.copy(a.inputs, box / "inputs.txt")
    said = note.read_text(encoding="utf-8-sig", errors="replace").strip() if note.is_file() else ""
    (box / "about.json").write_text(json.dumps({"file": file, "said": said, "before": a.before, "after": a.after, "shape": a.shape, "width": a.width,
                                                "covers": [c.replace("\\", "/") for c in a.covers.split(",") if c]}, indent=1), encoding="utf-8")
    (box / "right").mkdir()
    with tempfile.TemporaryDirectory(prefix="marks-", ignore_cleanup_errors=True) as t:
        pics = play(a, box, Path(t))
        for p in pics: shutil.copy(p, box / "right" / p.name)
    print(f"kept {a.name}: {len(pics)} pictures in {box / 'right'}; look at them once")


def check(a, box):
    work = Path(tempfile.mkdtemp(prefix=f"mark-{box.name}-"))
    try:
        pics, kept = play(a, box, work), sorted((box / "right").glob("*.png"))
        if not kept: return box.name, "FAIL no pictures were kept; add it again"
        if [p.name for p in pics] != [p.name for p in kept]: return box.name, "CHANGED: another number of pictures"
        diff = replay.pictures(box / "right", work / "now")
        if not diff: return box.name, "right"
        worst = max(diff, key=lambda d: d[2])
        replay.show(box / "right", work / "now", worst[0], box / "changed.png")
        return box.name, f"CHANGED: {len(diff)} of {len(pics)} pictures, most at frame {worst[0]}, {worst[2]} dots inside {worst[1]}; look at {box / 'changed.png'}"
    except (SystemExit, subprocess.TimeoutExpired) as e: return box.name, f"FAIL {e}"
    finally: shutil.rmtree(work, ignore_errors=True)


def touched(repo, since):
    git = lambda *w: subprocess.run(["git", "-C", str(repo), *w], capture_output=True, text=True, check=True).stdout
    top = git("rev-parse", "--show-toplevel").strip()
    return set(subprocess.run(["git", "-C", top, "diff", "--name-only", "-z", since, "--"], capture_output=True, text=True, check=True).stdout.split("\0"))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    path = lambda p: Path(p).resolve()
    ap.add_argument("--store", type=path, required=True); ap.add_argument("--rom", type=path)
    ap.add_argument("--title", type=path); ap.add_argument("--repo", type=path, default=Path.cwd())
    sub = ap.add_subparsers(dest="do", required=True)
    p = sub.add_parser("add"); p.add_argument("name"); p.add_argument("mark", type=path); p.add_argument("--exe", type=path, required=True)
    p.add_argument("--covers", default=""); p.add_argument("--shape"); p.add_argument("--width", type=int, default=0)
    p.add_argument("--after", type=int, default=2); p.add_argument("--before", type=int, default=0); p.add_argument("--inputs", type=path)
    p = sub.add_parser("run"); p.add_argument("names", nargs="*"); p.add_argument("--exe", type=path, required=True); p.add_argument("--since")
    sub.add_parser("list")
    a = ap.parse_args()
    sys.stdout.reconfigure(errors="replace")
    if a.do != "list" and not a.rom: ap.error("--rom is needed")
    if a.do == "add": return add(a)
    boxes = {b.parent.name: b.parent for b in sorted(a.store.glob("*/about.json"))}
    about = {n: json.loads((b / "about.json").read_text(encoding="utf-8")) for n, b in boxes.items()}
    if a.do == "list":
        for n, i in about.items(): print(f"{n}: {(i['said'].splitlines() or ['no note'])[0][:120]} | {', '.join(i['covers']) or 'covers no file'}")
        return
    todo = a.names or list(boxes)
    if unknown := [n for n in todo if n not in boxes]: sys.exit(f"no such mark: {', '.join(unknown)}")
    if a.since:
        changed = touched(a.repo, a.since)
        todo = [n for n in todo if changed & set(about[n]["covers"]) or not about[n]["covers"]]
    with ThreadPoolExecutor(2) as pool: results = list(pool.map(lambda n: check(a, boxes[n]), todo))
    for n, r in results: print(f"{n}: {r}")
    bad = sum(r != "right" for _, r in results)
    print(f"{'FAIL' if bad else 'PASS'} {len(results) - bad} of {len(results)} marks right, {len(boxes) - len(todo)} not played")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
