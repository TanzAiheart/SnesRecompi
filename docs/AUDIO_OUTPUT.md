# Opening the audio output

The desktop and Android host plays through SDL's default output. If that
cannot be opened the game still runs, without sound, and the message on screen
gives SDL's reason, for example
`No sound: BuildAAudioStream : AAUDIO_ERROR_UNAVAILABLE`. Before December 2026
it said only that no device could be opened, and the reason was in the log,
which a phone player cannot easily reach.

It is not given up after one failure:

1. On Android with SDL3, other ways are tried at once: without low latency
   (`SDL_ANDROID_LOW_LATENCY_AUDIO` = 0), then SDL's other audio drivers
   (OpenSL ES). A driver chosen with `SDL_AUDIO_DRIVER` is kept.
2. Everything is tried again after 3 s, then 10 s, then 30 s.
3. After that, each time the app comes back to the front.

When one works the message is `Sound is on`, and the log says how it was
opened: `audio device opened (without low latency, driver AAudio): ...`. Every
failure is logged with its driver and reason.

The host's code is tested with a simulated phone
(`tests/test_host_no_audio_device.py`). It has not been tried on a phone that
refuses its output. To build the Android order of tries on a PC, compile with
`-DSNESRECOMP_AUDIO_FALLBACKS=1`.

A device that opens but plays too slowly is a different matter:
[audio-producer-backpressure.md](audio-producer-backpressure.md).
