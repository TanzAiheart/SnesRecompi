"""Whole-map art (map_art.h), without a ROM."""
from pathlib import Path
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[2]


def test_map_art(tmp_path):
    cc = shutil.which('cc') or shutil.which('gcc')
    if not cc:
        pytest.skip('a C11 compiler is required')
    exe = tmp_path / 'map_art'
    subprocess.run([cc, '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-Wall',
                    '-DSNESRECOMP_REVERSE_DEBUG=0', '-Irunner/src', '-Irunner/src/snes',
                    'tests/ppu/ppu_map_art_test.c', 'runner/src/snes/map_art.c',
                    'runner/src/snes/ppu.c', 'runner/src/execution_mode.c', 'runner/src/snes/hd_jobs.c',
                    'runner/src/snes/ppu_legacy.c', '-lm', '-o', str(exe)], cwd=ROOT, check=True)
    subprocess.run([str(exe), str(tmp_path / "maps.art")], check=True)
