# VLC2SSGUI + VLC Manual Playback Preflight - 2026-06-11

Evidence folder:
`/tmp/vlc2ss-app-playback-20260611-191723`

## What Passed

- Stable VLC target is present:
  `/Applications/VLC.app/Contents/MacOS/VLC` reports
  `VLC version 3.0.23 Vetinari (3.0.23-0-g3697ebcb27)`.
- `/Applications/VLC.app/Contents/MacOS` had no `vlc2ss` payload in the live
  bundle search.
- External overlay paths exist:
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib`
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share`
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share/lua/extensions/VLC2SS.lua`
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump`
- `extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app` exists.
- Accessibility is enabled for UI automation: `true`.
- Current default system output is `Studio Display Speakers`, 8 output
  channels, 48000 Hz.
- The helper found 1936 local Music-library candidate files and wrote metadata
  to `music-candidates.tsv`.
- Idle telemetry correctly reported `status=no_provider`.

## Cycle 1 Attempt

Selected track:
`/Users/jeremyguillory/Music/Music/Media.localized/Music/Hi Fi Collective/The Audiophile Society 2023 Sampler (Headphones Mixes)/02 Slow Reduction.m4a`

Track format from `afinfo`:
`2 ch, 96000 Hz, alac from 24-bit source`, estimated duration `321.010000 sec`.

The helper launched VLC through the direct binary path with:

```sh
VLC_PLUGIN_PATH=build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins
VLC_DATA_PATH=build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share
VLC2SS_TELEMETRY_HELPER=build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump
/Applications/VLC.app/Contents/MacOS/VLC --aout=vlc2ss --vlc2ss-output=null <track>
```

Playback snapshot result:

- `cycle-1-playing-process.txt` showed `VLC2SSGUI` only; the launched VLC PID
  was no longer alive.
- The launched VLC PID was `59917`. It started at `19:22:04` and was gone by
  the `19:22:17` process snapshot.
- `/tmp/vlc2ss-vlc-safe-track-launch.log` was empty, so VLC wrote no stdout or
  stderr before exit.
- `~/Library/Logs/DiagnosticReports` had no fresh `VLC` crash report near the
  launch time.
- Unified logs for `process == "VLC"` only showed startup/XPC preference lines
  for PID `59917`; no crash, exception, or abort line was found in the checked
  launch window.
- `cycle-1-playing.json` remained `status=no_provider`.
- `input_levels`, `output_levels`, and `monitor_levels` were empty.
- Because no provider was active, meter movement and audible playback were not
  proven in this attempt.
- The captured screen for `cycle-1-playing.png` showed the macOS lock screen,
  so visible mouse/UI interaction with `VLC2SSGUI` and VLC could not be
  completed from this session.

## Current Classification

Result: `PARTIAL`

The preflight infrastructure is working and the app/package prerequisites are
present. The first direct-binary VLC launch path did not produce a live VLC2SS
provider, and the screen was locked during capture, so the full 10-cycle
playback and meter test could not be completed from this session.

Do not treat this as an audio-output failure yet. It is currently a
`provider_missing` failure for the direct helper launch path plus a
`locked_screen` blocker for mouse/UI validation. Continue through the visible
`VLC2SSGUI -> Settings -> VLC Launcher -> Launch Safe Attach` button after the
desktop is unlocked before judging playback or meters.

The available evidence does not prove a VLC crash. It proves an early exit or
handoff failure before VLC2SS published a provider.
