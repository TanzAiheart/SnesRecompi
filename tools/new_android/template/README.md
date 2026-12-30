# @NAME@ for Android

## Build

    ANDROID_HOME=<sdk> scripts/build_apk.sh <rom> <work-dir>

Needs Java 17+ and the Android SDK: platform 35, build-tools 35.0.0, NDK
27.2.12479018, cmake 3.31.6. The sources in `sources.json` are hash-pinned.
Commit or `git add` changes under `android/` first: only files git knows are
built. Raise `versionCode` in `app/build.gradle` for every APK you hand out.

The APK holds code generated from the ROM, never the ROM itself. It is for your
own devices; do not publish it. The launcher accepts only the ROM in
`../rom_identity.txt`.

The first screen, the touch controls and the in-game menu are the engine's:
`../snesrecomp/docs/ANDROID_APP.md`.
