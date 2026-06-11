# VLC2SS Slice 1 Validation Results - 2026-06-11

Purpose: record validation for the current uncommitted VLC2SS meter-source,
monitor, GUI, CoreAudio staging, and docs work before any commit split.

VLC 4 / `build-v2` note: the commands below used the repo's deprecated VLC 4
development harness because that was the only configured harness present in the
dirty tree. This result is historical regression coverage only. It is not
stable VLC 3.0.23 install, packaging, distribution, or `/Applications/VLC.app`
acceptance proof.

## Commands Run

```sh
meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
git diff --check
```

## Final Results

- `meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play`: passed.
- `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs`: passed.
  - Result: `1/1 modules+test_modules+test - VLC:test_modules_audio_output_vlc2ss OK`.
- `extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh`: passed.
  - Swift tests: 84 tests passed.
  - App bundle built at `extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app`.
  - First file-backend smoke passed.
  - `equal_mono_31` telemetry smoke passed and verified 192000 frames.
  - Renderer-control smoke passed.
  - 5.1 renderer smoke passed.
- `git diff --check`: passed.

## Failures Found And Fixed

### Deprecated VLC 4 Harness Drain Completion

Initial smoke run rendered the expected file-backend output but `vlc-static`
did not exit under `--play-and-exit`. The diff had moved drain handling into a
shared helper and dropped `aout_DrainedReport(aout)` from the VLC 4 callback
path. The compatibility fix restores `aout_DrainedReport(aout)` after
`DrainNow(aout)` in the deprecated VLC 4 `Drain()` callback so the historical
harness can exit cleanly.

### Meter Smoke Assertions

After the drain fix, `equal_mono_31` telemetry smoke failed because the smoke
scripts still required `sample_count > 0` in level telemetry. The new
meter-source publisher contract uses `sample_peak_linear` and `rms_linear` as
the visible meter signal and leaves sample counters at zero. The smoke scripts
and verifier now assert meter activity from positive peak or RMS values.

Updated files:

- `modules/audio_output/vlc2ss.c`
- `modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh`
- `modules/audio_output/vlc2ss/tools/run_renderer_control_smoke.sh`
- `modules/audio_output/vlc2ss/tools/verify_equal_mono_31.py`

## Commit Readiness

No files are staged. The current worktree is validation-green for the required
Slice 1 gates and is ready for narrow commit splitting.
