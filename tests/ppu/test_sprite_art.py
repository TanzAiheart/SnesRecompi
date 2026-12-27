"""Replacement art for sprites (sprite_art.h), without a ROM."""
from pathlib import Path
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[2]


def test_sprite_art(tmp_path):
    cc = shutil.which('cc') or shutil.which('gcc')
    if not cc:
        pytest.skip('a C11 compiler is required')
    exe = tmp_path / 'sprite_art'
    subprocess.run([cc, '-std=c11', '-O1', '-g', '-fsanitize=address,undefined', '-Wall',
                    '-DSNESRECOMP_REVERSE_DEBUG=0', '-Irunner/src', '-Irunner/src/snes',
                    'tests/ppu/ppu_sprite_art_test.c', 'runner/src/snes/sprite_art.c',
                    'runner/src/snes/ppu.c', 'runner/src/execution_mode.c', 'runner/src/snes/hd_jobs.c',
                    'runner/src/snes/ppu_legacy.c', '-lm', '-o', str(exe)], cwd=ROOT, check=True)
    subprocess.run([str(exe)], check=True)
