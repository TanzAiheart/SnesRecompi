"""tools/new_android/add_android.py on a synthetic project: what it writes, and that a
second run leaves the project's own changes alone. No ROM, SDK or toolchain."""
import json
import pathlib
import re
import shutil
import subprocess
import sys

import pytest

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = ROOT / 'tools/new_android/add_android.py'
pytestmark = pytest.mark.skipif(not shutil.which('keytool'), reason='no keytool')


def project(path, name="Fixture's Quest 2"):
    path.mkdir()
    template = (ROOT / 'tools/new_project/templates/CMakeLists.txt.in').read_text(encoding='utf-8')
    (path / 'CMakeLists.txt').write_text(template.replace('@PROJECT_NAME@', 'FixtureQuest'), encoding='utf-8')
    (path / 'VERSION').write_text('0.1.0\n')
    (path / 'rom_identity.txt').write_text(f'display_name = {name}\nrom_file = Fixture.sfc\nexpected_sha256 = {"ab" * 32}\n')
    return path


def add(path, *more):
    return subprocess.run([sys.executable, str(TOOL), str(path), *more], capture_output=True, text=True)


def test_adds_an_app_and_a_second_run_changes_nothing(tmp_path):
    p = project(tmp_path / 'game')
    run = add(p)
    assert run.returncode == 0, run.stderr
    java = p / 'android/app/src/main/java/io/snesrecomp/fixturesquest2'
    assert 'extends SnesGameActivity' in (java / 'GameActivity.java').read_text()
    gradle = (p / 'android/app/build.gradle').read_text()
    assert "applicationId 'io.snesrecomp.fixturesquest2'" in gradle and "targets 'FixtureQuest'" in gradle
    assert r"Fixture\'s Quest 2" in (p / 'android/app/src/main/res/values/strings.xml').read_text()
    cmake = (p / 'CMakeLists.txt').read_text()
    assert cmake.index('if(ANDROID)') < cmake.index('runner/runner.cmake)')
    assert re.search(r'SOURCES src/main\.c .*src/gen_stubs\.c', cmake)
    title = json.loads((p / 'title.json').read_text())
    assert title['android']['project'] == 'android'
    needs = re.search(r'foreach\(_field ([a-z ]+)\)', (ROOT / 'cmake/SnesGame.cmake').read_text())[1].split()
    assert not set(needs) - set(title)
    assert (p / 'scripts/build_apk.sh').stat().st_mode & 0o100 or sys.platform == 'win32'
    for f in p.rglob('*'):
        if f.is_file() and f.suffix not in ('.jar', '.keystore') and f.name not in ('CMakeLists.txt',):
            assert not re.search(r'@[A-Z_]+@', f.read_text(encoding='utf-8')), f

    (java / 'GameActivity.java').write_text('mine')
    before = {f: f.read_bytes() for f in p.rglob('*') if f.is_file()}
    assert add(p).returncode == 0
    assert before == {f: f.read_bytes() for f in p.rglob('*') if f.is_file()}


def test_two_projects_have_two_keys(tmp_path):
    keys = []
    for n in ('a', 'b'):
        p = project(tmp_path / n)
        assert add(p, '--id', 'com.example.' + n).returncode == 0
        keys.append((p / 'android/signing/app.keystore').read_bytes())
    assert keys[0] != keys[1]


def test_says_what_is_wrong(tmp_path):
    assert 'not a game project' in add(tmp_path).stderr
    assert 'no application id' in add(project(tmp_path / 'g'), '--id', 'Bad').stderr
