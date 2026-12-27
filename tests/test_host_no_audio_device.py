"""A machine whose sound cannot start still plays the game (ROM-free, the host's real code with a controlled SDL)."""
import os
from pathlib import Path
import re
import shutil
import subprocess

import pytest

ROOT = Path(__file__).resolve().parents[1]
HOST = ROOT / "runner/src/desktop/host_main.c"


def function(source, name):
    match = re.search(r"(?m)^static (?:void|bool) " + name + r"\([^;]*?\)\s*\{", source)
    assert match, f"missing: {name}"
    end, depth = match.end(), 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[match.start():end]


HARNESS = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint32_t Uint32;
#define SDL_INIT_AUDIO 0x10u
#define SDL_INIT_VIDEO 0x20u
#define SDL_INIT_GAMECONTROLLER 0x2000u
static Uint32 broken, tried[4];
static int tries, messages;
static char shown[64];
static bool snesrecomp_sdl_init(Uint32 flags) { tried[tries++] = flags; return !(flags & broken); }
static const char *SDL_GetError(void) { return "nothing to play on"; }
static void host_report_breadcrumb(const char *format, ...) { (void)format; }
static void snes_osd_push(const char *text, int ms) { assert(ms > 0); snprintf(shown, sizeof(shown), "%s", text); ++messages; }
/* AudioOpenOnce is replaced by a phone that opens only in the way `works` names. */
typedef unsigned SDL_AudioDeviceID;
#define SNESRECOMP_AUDIO_FALLBACKS 1
#define SDL_HINT_ANDROID_LOW_LATENCY_AUDIO "low"
#define SDL_HINT_AUDIO_DRIVER "driver"
static double now;
static double MonotonicSeconds(void) { return now; }
static SDL_AudioDeviceID g_audio_device;
static double g_audio_retry_at;
static unsigned g_audio_retries;
static char g_audio_reason[128];
static const char *hint, *chosen, *low, *works;
static char log_[256];
static Uint32 live = SDL_INIT_AUDIO;
static Uint32 SDL_WasInit(Uint32 f) { return live & f; }
static void SDL_QuitSubSystem(Uint32 f) { live &= ~f; }
static void SDL_SetHint(const char *n, const char *v) { *(!strcmp(n, "low") ? &low : &hint) = v; }
static void SDL_ResetHint(const char *n) { *(!strcmp(n, "low") ? &low : &hint) = 0; }
static const char *SDL_GetHint(const char *n) { assert(!strcmp(n, "driver")); return hint ? hint : chosen; }
static const char *SDL_GetCurrentAudioDriver(void) { return live ? (SDL_GetHint("driver") ? SDL_GetHint("driver") : "AAudio") : 0; }
static int SDL_GetNumAudioDrivers(void) { return 4; }
static const char *SDL_GetAudioDriver(int i) { static const char *d[] = { "AAudio", "openslES", "disk", "dummy" }; return d[i]; }
static bool AudioOpenOnce(const char *how) {
  (void)how; live = SDL_INIT_AUDIO;
  char way[32];
  snprintf(way, sizeof(way), "%s%s", SDL_GetCurrentAudioDriver(), low ? "-low" : "");
  strcat(log_, way); strcat(log_, " ");
  if (works && !strcmp(works, way)) { g_audio_device = 1; return true; }
  if (!g_audio_reason[0]) strcpy(g_audio_reason, "BuildAAudioStream : AAUDIO_ERROR_UNAVAILABLE and a long rest of the text");
  return false;
}
@FUNCTIONS@
static void again(const char *way) {
  works = way; now = 100; hint = low = 0; g_audio_device = 0; g_audio_retry_at = 0; g_audio_retries = 0;
  messages = 0; log_[0] = shown[0] = 0; live = SDL_INIT_AUDIO;
  AudioOpenAtStart();
}
int main(void) {
  const Uint32 all = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER;
  assert(InitSdl(all) && tries == 1 && tried[0] == all);
  tries = 0; broken = SDL_INIT_AUDIO;
  assert(InitSdl(all) && tries == 2 && tried[1] == (SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER));
  tries = 0; broken = SDL_INIT_VIDEO;
  assert(!InitSdl(all));                                       /* no picture: still a reason to stop */
  tries = 0;
  assert(!InitSdl(SDL_INIT_VIDEO) && tries == 1);              /* a capture never asks for sound */
  again("AAudio");
  assert(!strcmp(log_, "AAudio ") && !messages && g_audio_device && !AudioRetry());
  AudioRetrySoon(); assert(!g_audio_retry_at);                 /* nothing to retry */
  again("AAudio-low");
  assert(!strcmp(log_, "AAudio AAudio-low ") && !messages && low);
  again("openslES");
  assert(!strcmp(log_, "AAudio AAudio-low openslES ") && !messages && !strcmp(hint, "openslES"));
  /* Nothing works: the reason is on screen, and it is tried 3, 10 and 30 s later. */
  again(0);
  assert(messages == 1 && strstr(shown, "No sound: BuildAAudioStream : AAUDIO_ERROR_UNAVAILABLE"));
  assert(!hint && !low);
  int opens = 0;
  for (; now < 400; now += 0.1) { log_[0] = 0; assert(!AudioRetry()); opens += log_[0] != 0; }
  assert(opens == 3 && messages == 1 && !g_audio_retry_at);
  /* Back in front, and whatever held the output has let go. */
  AudioRetrySoon(); works = "AAudio"; now += 1;
  assert(AudioRetry() && g_audio_device && messages == 2 && !AudioRetry());
  /* A driver the player or a script chose is kept. */
  chosen = "AAudio"; again(0);
  assert(!strcmp(log_, "AAudio AAudio-low "));
  return 0;
}
'''


def test_missing_sound_does_not_stop_the_start(tmp_path):
    compiler = os.environ.get("CC") or shutil.which("gcc") or shutil.which("cc")
    if not compiler:
        pytest.skip("C compiler required")
    source = HOST.read_text(encoding="utf-8")
    cfile = tmp_path / "no_audio.c"
    cfile.write_text(HARNESS.replace("@FUNCTIONS@", "\n".join(function(source, name) for name in
                       ("InitSdl", "AudioOpen", "AudioOpenAtStart", "AudioRetrySoon", "AudioRetry"))),
                     encoding="utf-8")
    exe = tmp_path / ("no_audio.exe" if os.name == "nt" else "no_audio")
    subprocess.run([compiler, "-std=c11", "-Wall", "-Wextra", str(cfile), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True, timeout=10)
