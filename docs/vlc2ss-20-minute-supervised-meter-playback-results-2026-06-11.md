# VLC2SS 20-Minute Supervised Meter Playback Results

Date: 2026-06-11
Evidence folder: `/tmp/vlc2ss-app-playback-20260611-222452`
Tester: Codex
Session state: gui_blocked
Output mode: safe_attach_only

## Verdict

PARTIAL

## Summary

The safe-attach telemetry path passed across eight corrected playback cycles
using `/Applications/VLC.app` 3.0.23 and the external staged `vlc2ss` overlay.
All corrected cycles reached `status=active`, published provider IDs, advanced
rendered-frame counters, and showed nonzero input/monitor meter levels. Captured
telemetry ended honestly as `no_provider` after VLC was stopped.

The run is partial, not pass, because the GUI process launched but exposed zero
Accessibility windows and screenshots were black in this session. That blocked
visual meter review, tab click-around, Meter Floor interaction, Diagnostics
copy, and visible renderer-control testing. Renderer-control socket switching
was also blocked under the sandboxed VLC launch: each dummy VLC log reported
`VLC2SS: control startup: socket bind failed: Operation not permitted`. A
requested outside-sandbox focused renderer-control probe was not approved, so
renderer switching remains unverified in this run.

Preflight gates:

- `scripts/verify-stable-vlc-baseline.sh --require-pristine-app`: passed for
  `/Applications/VLC.app` 3.0.23 with `stable_vlc_app_pristine=1`.
- `ninja -C build-tests-v2 test/test_modules_audio_output_vlc2ss`: passed.
- `./build-tests-v2/test/test_modules_audio_output_vlc2ss`: passed.
- `swift test --package-path extras/vlc2ss/vlc2ssgui`: passed 116 tests.
- `git diff --check`: clean.
- Rebuilt GUI bundle with
  `extras/vlc2ss/vlc2ssgui/Scripts/build-app-bundle.sh`.

## Tracks Tested

| Cycle | Track | Format | Renderer Mode | Telemetry | GUI Meter Result | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 2 | `01 War.m4a` | 96 kHz ALAC stereo | `vlc_stereo` | active, 2 in, 31 out, 4,222,956 frames at 40s | not visible | input peak 0.955, RMS 0.182 |
| 3 | `08 Blues For Anxious.m4a` | 96 kHz ALAC stereo | `vlc_stereo` | active, 2 in, 31 out, 4,227,052 frames at 40s | not visible | input peak 0.800, RMS 0.193 |
| 4 | `03 Vidala Sin Voz.m4a` | 96 kHz ALAC stereo | `vlc_stereo` | active, 2 in, 31 out, 4,227,052 frames at 40s | not visible | lower RMS, 0.060 |
| 5 | `02 Valle de Rodalquilar (74 bpm).mp3` | 44.1 kHz MP3 stereo | `vlc_stereo` | active, 2 in, 31 out, 1,937,691 frames at 40s | not visible | highest RMS, 0.297; peak over 1.0 reported by telemetry |
| 6 | `The Ecology of Magic.mp3` | 44.1 kHz MP3 mono | `vlc_mono` | active, 1 in, 31 out, 1,937,644 frames at 40s | not visible | mono input correctly surfaced |
| 7 | `12 Izvor (M051A-HR - Fall 2020 release).wav` | 44.1 kHz WAV stereo | `vlc_stereo` | active, 2 in, 31 out, 1,942,585 frames at 40s | not visible | quietest file, RMS 0.0022 |
| 8 | `Jeremy's burn.2.m4a` | 48 kHz AAC stereo | `vlc_stereo` | active, 2 in, 31 out, 2,111,468 frames at 40s | not visible | compressed AAC path active |
| 9 | `11 Serenade for Strings in E Major Op. 22 Mov. 5.m4a` | 96 kHz ALAC stereo | `vlc_stereo` | active, 2 in, 31 out, 4,222,956 frames at 40s | not visible | orchestral/dynamic ALAC path active |

All corrected cycles reported `backend_name=null`, `backend_physical_proof=0`,
and no physical CoreAudio output proof. Telemetry showed `underrun_count=0`,
`overrun_count=0`, and `level_stats_drop_count=0` for the corrected cycle
40-second snapshots.

## Renderer Switching

Not verified. The non-visual control path could not start inside the sandbox:
the corrected dummy VLC logs for cycles 2, 5, 7, and 8 include
`control startup: socket bind failed: Operation not permitted`. Because no live
control registry was created for these providers, no `set_renderer_mode`
command could be sent during this run.

The audio renderer selected by automatic mode did vary correctly by input
layout: stereo files reported `vlc_stereo`, while the mono speech MP3 reported
`vlc_mono`.

## Meter Floor / Ballistics Observations

Not visually verified. GUI screenshots were black and the process exposed zero
Accessibility windows, so Meter Floor and visible ballistics behavior could not
be tested.

Telemetry-level behavior was plausible across material types:

- dense/transient ALAC files showed high peak and moderate RMS activity;
- quiet WAV showed very low RMS activity;
- mono speech surfaced one input channel and two monitor channels;
- all corrected cycles carried nonzero input and monitor levels while active.

## Diagnostics / Settings Observations

Not visually verified. `VLC2SSGUI` launched and logged active-profile load,
renderer inventory refresh with 20 renderers, and telemetry poller startup, but
the session exposed no GUI window to Accessibility.

## Stale Provider / Shutdown

Passed at telemetry level. After the final VLC cycle was killed and the GUI was
left running, `cycle-99-stale-provider.json` reported `status=no_provider` with
empty provider and zero meter arrays. The `quit-apps` evidence step then quit
VLC/VLC2SSGUI.

## Failures Or Anomalies

- GUI was blocked: process existed, but screenshots were black and Accessibility
  reported zero windows.
- The runbook helper's default `launch-vlc-safe-track` path exited before
  publishing active telemetry for cycle 1. A foreground dummy-interface VLC
  launch was then used for corrected cycles 2-9.
- Process snapshots taken by the helper intermittently logged
  `sysmond service not found` / `pgrep: Cannot get process list` in the sandbox.
- Renderer-control socket startup failed in sandbox with `Operation not
  permitted`, so renderer switching is unverified.
- A shell automation false start briefly wrote malformed cycle notes before the
  corrected bash loop. Corrected telemetry files for cycles 2-9 are the runtime
  evidence set.

## Evidence Files

- `/tmp/vlc2ss-app-playback-20260611-222452/preflight.txt`
- `/tmp/vlc2ss-app-playback-20260611-222452/music-candidates.tsv`
- `/tmp/vlc2ss-app-playback-20260611-222452/notes.md`
- `/tmp/vlc2ss-app-playback-20260611-222452/telemetry/cycle-2-manual-check.json`
  through `cycle-9-manual-check.json`
- `/tmp/vlc2ss-app-playback-20260611-222452/telemetry/cycle-2-active-40s.json`
  through `cycle-9-active-40s.json`
- `/tmp/vlc2ss-app-playback-20260611-222452/telemetry/cycle-99-stale-provider.json`
- `/tmp/vlc2ss-app-playback-20260611-222452/logs/cycle-2-vlc-dummy.log`
  through `cycle-9-vlc-dummy.log`
- `/tmp/vlc2ss-vlc-safe-track-launch.log`

## Follow-Up Work

- Run the GUI-visible click-around pass in an unlocked desktop session where
  `VLC2SSGUI` exposes windows to Accessibility and screenshots capture the app.
- Run one renderer-control probe outside the sandbox so the Unix socket can bind
  and `set_renderer_mode equal_mono_31` / `set_renderer_mode auto` can be
  verified during active playback.
- Consider updating the runbook helper to support `-I dummy --no-media-library`
  launches for headless telemetry evidence, while keeping GUI launches for
  supervised visual passes.
