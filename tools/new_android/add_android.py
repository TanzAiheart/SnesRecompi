#!/usr/bin/env python3
"""Add an Android app to a game project (docs/ANDROID_APP.md).

    python3 snesrecomp/tools/new_android/add_android.py [project] [--id io.snesrecomp.mygame]

Writes android/, scripts/build_apk.sh and the android part of title.json, puts
the Android branch into CMakeLists.txt, and makes the app a signing key of its
own. The app is the engine's: the first screen, the touch controls and the
in-game menu, with every extra off. Files that exist are left alone, so a second
run only adds what is missing.
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path
from xml.sax.saxutils import escape

HERE = Path(__file__).resolve().parent
TOKEN = re.compile(r'@([A-Z_]+)@')
BINARY = {'.jar', '.png', '.webp'}
BRANCH = '''# Android: the shared framework recipe builds libmain.so for SDLActivity.
# snesrecomp/tools/build_android.py supplies SNESRECOMP_GENERATED_DIR and the
# hash-pinned third-party sources (android/sources.json).
if(ANDROID)
    set(SNESRECOMP_ENABLE_MODS ON CACHE BOOL "" FORCE)
    include(${SNESRECOMP_ROOT}/cmake/SnesAndroidDependencies.cmake)
    include(${SNESRECOMP_ROOT}/cmake/SnesGame.cmake)
    snesrecomp_add_game(%s
        SOURCES %s
        DEFINITIONS SNES_GAME_VERSION="${SNESRECOMP_BUILD_VERSION}"
                    SNES_GAME_TITLE="%s")
    return()
endif()

'''


def identity(project):
    values = {}
    for line in (project / 'rom_identity.txt').read_text(encoding='utf-8').splitlines():
        m = re.match(r'\s*([a-z0-9_]+)\s*=\s*"?(.*?)"?\s*$', line)
        if m:
            values[m[1]] = m[2]
    for key in ('display_name', 'rom_file', 'expected_sha256'):
        if not values.get(key):
            raise SystemExit(f'add_android: rom_identity.txt has no {key}')
    return values


def cmake(project, name):
    """The executable's name, and the text with the Android branch in it."""
    path = project / 'CMakeLists.txt'
    text = path.read_text(encoding='utf-8')
    found = re.search(r'add_executable\((\w+)([^)]*)\)', text)
    if not found:
        raise SystemExit('add_android: no add_executable() in CMakeLists.txt')
    if re.search(r'(?m)^\s*if\s*\(ANDROID\)', text):
        return found[1], None
    sources = re.findall(r'(?:\$\{CMAKE_SOURCE_DIR\}/)?(src/\S+\.(?:c|cpp|cc))\b', found[2])
    if not sources:
        raise SystemExit('add_android: no src/ files in add_executable(); add the if(ANDROID) branch by hand (docs/ANDROID_APP.md)')
    # Before the first use of the desktop runner, and before the comment over it.
    runner = re.search(r'(?m)^(?:#.*\n)*set\(SNESRECOMP_ENABLE_MODS|^(?:#.*\n)*include\(\$\{SNESRECOMP_ROOT\}/runner/runner\.cmake\)', text)
    if not runner:
        raise SystemExit('add_android: CMakeLists.txt does not include runner.cmake; add the if(ANDROID) branch by hand (docs/ANDROID_APP.md)')
    branch = BRANCH % (found[1], ' '.join(sources), name.replace('\\', '').replace('"', ''))
    return found[1], text[:runner.start()] + branch + text[runner.start():]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('project', nargs='?', type=Path, default=Path('.'))
    p.add_argument('--id', help='application id (default: io.snesrecomp.<name>); it can never change once the app is installed')
    a = p.parse_args()
    project = a.project.resolve()
    if not (project / 'rom_identity.txt').is_file() or not (project / 'CMakeLists.txt').is_file():
        raise SystemExit(f'add_android: {project} is not a game project (no rom_identity.txt or CMakeLists.txt)')
    rom = identity(project)
    name = rom['display_name']
    slug = re.sub(r'[^a-z0-9]', '', name.lower()) or 'game'
    package = a.id or 'io.snesrecomp.' + ('g' + slug if slug[0].isdigit() else slug)
    if not re.fullmatch(r'[a-z][a-z0-9_]*(\.[a-z][a-z0-9_]*)+', package):
        raise SystemExit(f'add_android: {package} is no application id')
    executable, listing = cmake(project, name)
    prefix = re.sub(r'[^A-Z0-9]', '_', package.rsplit('.', 1)[1].upper())
    values = {'PACKAGE': package, 'PACKAGE_PATH': package.replace('.', '/'), 'EXECUTABLE': executable, 'NAME': name,
              # Android reads ' and \ in a string resource itself.
              'NAME_XML': escape(name.replace('\\', '\\\\').replace("'", "\\'")), 'SIGNING_PREFIX': prefix}
    made = []

    def put(source, target):
        if target.exists():
            return
        target.parent.mkdir(parents=True, exist_ok=True)
        if source.suffix in BINARY:
            shutil.copyfile(source, target)
        else:
            text = TOKEN.sub(lambda m: values[m[1]], source.read_text(encoding='utf-8'))
            target.write_text(text, encoding='utf-8', newline='\r\n' if source.suffix == '.bat' else '\n')
        if target.name in ('gradlew', 'build_apk.sh'):
            target.chmod(0o755)
        made.append(target.relative_to(project).as_posix())

    template = HERE / 'template'
    for source in sorted(template.rglob('*')):
        if not source.is_file():
            continue
        part = source.relative_to(template)
        if part.suffix == '.java':
            part = part.parent / package.replace('.', '/') / part.name
        put(source, project / 'android' / part)
    put(HERE / 'build_apk.sh.in', project / 'scripts/build_apk.sh')

    key = project / 'android/signing/app.keystore'
    if not key.exists():
        tool = shutil.which('keytool')
        if not tool:
            raise SystemExit('add_android: keytool is missing (it comes with Java 17); run this again once it is there')
        subprocess.run([tool, '-genkeypair', '-keystore', str(key), '-storetype', 'PKCS12', '-alias', 'androiddebugkey', '-storepass', 'android',
                        '-keypass', 'android', '-keyalg', 'RSA', '-keysize', '2048', '-validity', '18250',
                        '-dname', 'CN=' + prefix], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        made.append('android/signing/app.keystore')

    path = project / 'title.json'
    title = json.loads(path.read_text(encoding='utf-8')) if path.is_file() else {}
    before = json.dumps(title)
    main_c = project / 'src/main.c'
    seats = re.search(r'\.num_players\s*=\s*([1-8])\b', main_c.read_text(encoding='utf-8')) if main_c.is_file() else None
    # What snesrecomp_add_game (cmake/SnesGame.cmake) requires.
    for key, value in {'executable': executable, 'name': name, 'players': int(seats[1]) if seats else 1, 'identity': 'rom_identity.txt',
                       'mods': 'mods/preloaded', 'widescreen': False, 'netplay': False, 'cfg_dir': 'recomp',
                       'android': {'project': 'android', 'sources': 'android/sources.json', 'signing_prefix': prefix}}.items():
        title.setdefault(key, value)
    if json.dumps(title) != before:
        path.write_text(json.dumps(title, indent=2, ensure_ascii=False) + '\n', encoding='utf-8', newline='\n')
        made.append('title.json')
    if listing:
        (project / 'CMakeLists.txt').write_text(listing, encoding='utf-8', newline='\n')
        made.append('CMakeLists.txt')
    if not (project / 'VERSION').is_file():
        raise SystemExit('add_android: the project has no VERSION file; the app takes its version from it')

    print('\n'.join('  ' + m for m in made) or '  nothing to add')
    print(f'{name}: {package}\nNext: git add -A && scripts/build_apk.sh <rom> <work-dir>')


if __name__ == '__main__':
    sys.exit(main())
