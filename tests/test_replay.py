"""tools/replay.py and tools/marks.py without a game: a stand-in for one writes the pictures and the traces."""
import json
import os
import subprocess
import sys
import zipfile
from pathlib import Path

import pytest

Image = pytest.importorskip("PIL.Image")
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import marks  # noqa: E402
import replay  # noqa: E402


@pytest.fixture
def game(monkeypatch):
    """What each "exe" does: (width asked for) -> colour of a dot, frame its memory changes."""
    does = {}

    def run(cmd, env=None, stdout=None, **k):
        if cmd[0] == "git": return real(cmd, stdout=stdout, **k)
        opt = {c: cmd[i + 1] for i, c in enumerate(cmd) if c.startswith("--") and i + 1 < len(cmd)}
        look = does[Path(cmd[0]).stem]
        look.setdefault("ini", []).append(Path(opt["--config"]).read_text())
        out, last = Path(opt["--capture-out"]), int(opt["--exit-at-frame"])
        width, height = map(int, opt["--capture-size"].split("x"))
        parts = look.get("parts", 1 << 30)
        Path(env["SNESRECOMP_STATE_TRACE"]).write_text(
            "frame,wram\n" + "".join(f"{f},{f + (f >= parts):08x}\n" for f in range(1, last + 1)))
        Path(env["SNESRECOMP_WRAM_TRACE_FILE"]).write_text(f'{{"f":{parts},"adr":"0x0010","old":"0x00","val":"0x01"}}\n')
        for f in range(int(opt["--capture-from"]), last + 1, int(opt["--capture-every"])):
            im = Image.new("RGB", (width, height))
            im.putpixel((width // 2 - 128 + look.get("x", 5), 7), (0, 0, look.get("dot", 1)))
            im.save(out / f"frame_{f:06d}.png")
        return subprocess.CompletedProcess(cmd, 0)
    real = subprocess.run
    monkeypatch.setattr(replay.subprocess, "run", run)
    return does


@pytest.fixture
def mark(tmp_path):
    z = tmp_path / "mark-1.zip"
    pic = tmp_path / "p.png"
    Image.new("RGB", (400, 224)).save(pic)
    with zipfile.ZipFile(z, "w") as f:
        f.writestr("report.json", json.dumps({"before_frames": 600, "wram_crc32": f"{600:08x}", "note": ""}))
        f.write(pic, "picture.png")
        for n in ("before.sav", "state.sav", "inputs.txt"): f.writestr(n, "x")
        f.writestr("settings.txt", "[Graphics]\nVSync = 1\n")
        f.writestr("hashes.txt", "# c\n" + "".join(f"{n} {n:08x}\n" for n in range(60, 600, 60)))
    z.with_suffix(".txt").write_text("the door is black", encoding="utf-8")
    return z


def go(monkeypatch, tmp_path, mark, *more):
    to = tmp_path / f"to{len(list(tmp_path.glob('to*')))}"
    monkeypatch.setattr(sys, "argv", ["replay.py", str(mark), "--new", str(tmp_path / "new.exe"), "--rom", "r.sfc", "--to", str(to), *more])
    replay.main()
    return json.loads((to / "result.json").read_text()), to


def test_answers(game, mark, tmp_path, monkeypatch, capsys):
    old = ("--old", str(tmp_path / "old.exe"))
    game.update(old={}, new={})
    assert go(monkeypatch, tmp_path, mark, *old)[0]["answer"] == "nothing differs"
    game["new"]["dot"] = 9                       # a dot of blue that a grey picture would lose
    r, to = go(monkeypatch, tmp_path, mark, *old)
    assert r["answer"] == "only the picture differs" and (to / "compare.png").is_file()
    assert r["leaves_recording_at"] == {"old": 0, "new": 0}
    assert r["pictures"][0][1:] == [[77, 7, 78, 8], 1]
    names = tmp_path / "names.txt"
    names.write_text("0010 2 door\n")
    (tmp_path / "t.json").write_text('{"names": "names.txt", "settings": {"Gameplay.Hint": 0}}')
    game["new"]["parts"] = 300
    r, _ = go(monkeypatch, tmp_path, mark, *old, "--title", str(tmp_path / "t.json"))
    assert r["answer"] == "the game parts at frame 300" and r["leaves_recording_at"] == {"old": 0, "new": 300}
    said = capsys.readouterr().out
    assert "said: the door is black" in said and "new: door 00>01" in said
    assert "[Gameplay]\nHint = 0" in game["new"]["ini"][-1] and "VSync = 1" in game["new"]["ini"][-1]


def test_middle(game, mark, tmp_path, monkeypatch):
    game["new"] = {}
    r, _ = go(monkeypatch, tmp_path, mark, "--middle")
    assert r["answer"].startswith("the middle is the console's own")
    assert ["Widescreen = 0" in i for i in game["new"]["ini"]].count(True) == 1


def test_kept_marks(game, mark, tmp_path, monkeypatch, capsys):
    repo = tmp_path / "repo"
    (repo / "sub").mkdir(parents=True)
    git = lambda *a: subprocess.run(["git", "-C", str(repo), "-c", "user.name=t", "-c", "user.email=t@t", *a], check=True, capture_output=True)
    (repo / "sub/a.c").write_text("1"); (repo / "b.c").write_text("1")
    git("init"); git("add", "."); git("commit", "-m", "x"); git("tag", "v1")
    store = tmp_path / "store"
    base = ["marks.py", "--store", str(store), "--rom", "r.sfc", "--repo", str(repo / "sub")]

    def run(*a):
        monkeypatch.setattr(sys, "argv", base + list(a))
        try: marks.main()
        except SystemExit as e: assert e.code in (False, True), e.code; return capsys.readouterr().out, bool(e.code)
        return capsys.readouterr().out, False
    game.update(good={}, bad={"dot": 2})
    run("add", "door", str(mark), "--exe", "good.exe", "--covers", "sub/a.c")
    assert "door: the door is black | sub/a.c" in run("list")[0]
    assert run("run", "--exe", "good.exe") == ("door: right\nPASS 1 of 1 marks right, 0 not played\n", False)
    assert "CHANGED" in run("run", "--exe", "bad.exe")[0] and (store / "door/changed.png").is_file()
    (repo / "b.c").write_text("2")
    assert run("run", "--exe", "bad.exe", "--since", "v1") == ("PASS 0 of 0 marks right, 1 not played\n", False)
    (repo / "sub/a.c").write_text("2")
    assert run("run", "--exe", "bad.exe", "--since", "v1")[1]
