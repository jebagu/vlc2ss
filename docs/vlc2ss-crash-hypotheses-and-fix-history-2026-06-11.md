# VLC2SS VLC Crash Incident, Hypotheses, And Fix History

Date: 2026-06-11
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## Current Incident

User report:

```text
i just opened both program
i started a song in vlc and it crashed right away
```

Observed runtime facts:

- `VLC2SSGUI` was running from the repo-local app bundle:
  `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss/extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app/Contents/MacOS/VLC2SSGUI`
- The GUI log showed a VLC2SS provider for the user-reported run:

```text
2026-06-11T22:40:38.747+03:00 status=active provider=vlc2ss-73537-0
2026-06-11T22:40:42.152+03:00 status=stale provider=vlc2ss-73537-0
2026-06-11T22:40:42.656+03:00 status=no_provider provider=unavailable
```

- Unified logs for that same PID show that `VLC` PID `73537` was launched by
  `VLC2SSGUI` and then `Breakpad` crash reporting started:

```text
2026-06-11 22:40:31.852 VLC[73537] startup
2026-06-11 22:40:40.249 crash_report_sender[73747] started
2026-06-11 22:40:46.294 VLC[73537] termination reported by proc_exit
```

- `~/Library/Logs/DiagnosticReports` did not receive a fresh Apple `.ips` file
  after `22:39`, so the `22:40` crash has system-log and Breakpad evidence but
  no Apple stack report.
- The most recent VLC `.ips` with a usable stack is
  `~/Library/Logs/DiagnosticReports/VLC-2026-06-11-222821.ips`. It is not a
  perfect match for the user run because it was launched under Codex and
  terminated by `zsh`, but it still loaded the external `libvlc2ss_plugin.dylib`
  and includes a VLC2SS thread in the flush/drain path:

```text
libvlc2ss_plugin.dylib: Flush -> DrainNow
thread state: pc=0
exception: EXC_BAD_ACCESS / SIGBUS
```

- VLC preferences currently persist VLC2SS as the audio output:

```text
~/Library/Preferences/org.videolan.vlc/vlcrc
aout=vlc2ss
```

## Current Best Diagnosis

Confirmed root cause as of `23:11` on 2026-06-11:

`scripts/build-stable-vlc3-package.sh` omitted
`modules/audio_output/vlc2ss/vlc2ss_monitor_backend.c` from the stable VLC 3
plugin source list. Because the plugin is linked as a VLC bundle with
`-undefined dynamic_lookup`, the build still succeeded, but the staged
`libvlc2ss_plugin.dylib` contained unresolved internal symbols:

```text
(undefined) external _vlc2ss_monitor_backend_clean
(undefined) external _vlc2ss_monitor_backend_discard_handoff
(undefined) external _vlc2ss_monitor_backend_get_diagnostics
(undefined) external _vlc2ss_monitor_backend_play_route_test
(undefined) external _vlc2ss_monitor_backend_prepare
(undefined) external _vlc2ss_monitor_backend_push_rt
(undefined) external _vlc2ss_monitor_backend_start
```

At runtime, VLC3 safe attach could start and publish a provider, but the first
flush/drain lifecycle callback eventually called one of those missing symbols.
The crash matrix narrowed the failure to this sequence:

```text
VLC2SS lifecycle: VLC3 Flush callback wait=1
VLC2SS lifecycle: DrainNow enter ...
VLC2SS lifecycle: DrainNow after backend drain ...
```

The next intended call was `vlc2ss_monitor_backend_discard_handoff`. Apple crash
reports from the failing matrix runs showed the VLC audio-output thread at:

```text
pc=0
libvlc2ss_plugin.dylib: DrainNow -> Flush
exception: EXC_BAD_ACCESS / SIGBUS
```

After adding `vlc2ss_monitor_backend.c` to the stable package source list, the
staged dylib defines the monitor backend symbols and has no unresolved internal
`_vlc2ss_*` symbols. The post-fix matrix reaches:

```text
DrainNow after monitor discard
DrainNow after timing drain
DrainNow exit
FlushNow exit
Stop exit
Close enter
```

Separate but important: because VLC itself has persisted `aout=vlc2ss`, opening
VLC manually is not a clean control path. A normal VLC launch can still try to
use VLC2SS, and if it is not launched with the expected external overlay
environment, debug evidence becomes ambiguous.

## Hypothesis History

### Hypothesis 1: `/Applications/VLC.app` was contaminated with VLC2SS payloads

Reason:

- Earlier install/package work had to avoid copying VLC2SS plugins, Lua files,
  renderer assets, helper binaries, or plugin caches into the live VLC bundle.
- A contaminated app bundle would make normal VLC launches behave differently
  from clean VideoLAN VLC.

What was tried:

- Added and followed the stable VLC baseline rule in `AGENTS.md`.
- Verified `/Applications/VLC.app` is VLC `3.0.23`.
- Ran pristine-app checks through `scripts/verify-stable-vlc-baseline.sh`.
- Reworked launch/package flow to load VLC2SS through external
  `VLC_PLUGIN_PATH` and `VLC_DATA_PATH`.

Current status:

- The app-bundle contamination hypothesis is mostly ruled out for the current
  package path.
- The remaining related problem is user preference contamination:
  `vlcrc` persists `aout=vlc2ss`.

### Hypothesis 2: VLC 4.x artifacts were being used against VLC 3.0.23

Reason:

- This checkout contains older VLC 4 development artifacts and `build-v2`
  paths.
- A VLC 4 plugin ABI mismatch against `/Applications/VLC.app` could crash or
  fail immediately.

What was tried:

- Established VLC `3.0.23` as the release baseline.
- Added warnings not to use `build-v2` or VLC 4.x artifacts for install or
  launch.
- Built a VLC 3-compatible stable overlay package.
- Verified the plugin exports the VLC 3 module entry point:
  `_vlc_entry__3_0_0f`.

Current status:

- Partly confirmed, but not because of a VLC 4 artifact. The actual stable VLC
  3 package was missing a VLC2SS source file while still linking successfully
  via dynamic lookup.
- Fixed by adding `vlc2ss_monitor_backend.c` to
  `scripts/build-stable-vlc3-package.sh`.
- Guard added: the stable package build now fails if `nm -m` finds unresolved
  internal `_vlc2ss_*` symbols in `libvlc2ss_plugin.dylib`.

### Hypothesis 3: The GUI launched physical CoreAudio too early

Reason:

- CoreAudio/HAL failures can make VLC disappear without a useful crash report.
- The active profile selects:

```text
production_device=Orbisonic Aux Cable
production_channels=0+31
monitor_device=Studio Display Speakers
monitor_enabled=true
```

What was tried:

- Added `VLC2SSOutputMode`:
  - `safeAttach`: `--aout=vlc2ss --vlc2ss-output=null`
  - `physicalCoreAudio`: `--aout=vlc2ss --vlc2ss-output=coreaudio
    --vlc2ss-enable-coreaudio-output
    --vlc2ss-enable-physical-monitor-output`
- Added `VLC2SSPhysicalOutputProbeGate`.
- Added GUI gating so physical output is disabled unless probe facts approve it.
- Added tests for rejected probe conditions and physical-mode launch arguments.

Current status:

- The physical-CoreAudio-too-early hypothesis was valid for the original design
  risk and was addressed.
- It does not fully explain the current `22:40` crash because the GUI safe
  attach button launches `--vlc2ss-output=null`, and the provider was seen
  before the process died.

### Hypothesis 4: The preview-only monitor diagnostics path crashed

Reason:

- Safe attach bypasses physical monitor output.
- The previous implementation still reached monitor diagnostics in a state that
  had not been initialized like the physical monitor backend.

What was tried:

- Added `SetMonitorPreviewState`.
- Added `GetMonitorDiagnostics`.
- Bypassed `vlc2ss_monitor_backend_prepare/start` when monitor physical output
  is disabled.
- Initialized preview-only diagnostics without calling the physical monitor
  backend diagnostics path.
- Initialized monitor backend atomics on all prepare paths.
- Added unit assertions for preview-only diagnostics.

Current status:

- The preview-only diagnostics fix was valid.
- The current crash was adjacent but different: the stable package did not link
  the monitor backend implementation, so preview-only teardown called an
  unresolved symbol at drain time.
- Additional hardening now makes
  `vlc2ss_monitor_backend_discard_handoff()` a no-op when the handoff ring is
  not prepared.

### Hypothesis 5: 7.1 / `3F2M2R/LFE` media selected the wrong renderer or no renderer

Reason:

- The first reported media crash involved multichannel content.
- A wrong renderer for VLC's decoded channel layout could fail immediately.

What was tried:

- Reproduced with a user 7.1 FLAC.
- Added debug checkpoints around `Start`.
- Confirmed safe attach could reach:

```text
input_channels=8
vlc_layout=3F2M2R/LFE
renderer=vlc_3f2m2r_lfe
backend=null
monitor_route_state=preview-only
Start returning success
```

- Added a deterministic 7.1 WAV fixture to
  `modules/audio_output/vlc2ss/tools/make_smoke_fixture.py`.
- Updated `scripts/build-stable-vlc3-package.sh` so the null smoke uses the 7.1
  fixture and requires:

```text
VLC2SS audio output started
monitor_route_state=preview-only
renderer=vlc_3f2m2r_lfe
```

Current status:

- Mostly ruled out. The stable package smoke passes this path.
- Renderer selection is not the leading crash theory now.

### Hypothesis 6: Direct helper launches were unreliable because the parent shell exited

Reason:

- Early headless runs showed VLC disappearing or telemetry staying
  `no_provider`, but wrapper runs could stay alive.

What was tried:

- Wrote manual playback preflight/runbook docs.
- Compared direct helper launch vs wrapper launch.
- Added bounded smoke tests that classify "started and stayed alive long
  enough" separately from normal VLC exit codes.

Current status:

- This explained some false failures in automation.
- It does not explain the user-visible 22:40 GUI-launched crash, because that
  run started from `VLC2SSGUI` and launched Breakpad.

### Hypothesis 7: VLC preferences persist `aout=vlc2ss` and make manual VLC unsafe

Reason:

- `~/Library/Preferences/org.videolan.vlc/vlcrc` currently contains:

```text
aout=vlc2ss
```

What was tried:

- Confirmed the persisted setting from disk.
- Confirmed no corresponding `vlc2ss-output` preference in the checked `vlcrc`
  search output.

Current status:

- Confirmed problem.
- This may not be the direct cause of the GUI-launched crash, because the GUI
  passes explicit safe-attach args.
- It does mean manual VLC launches are not a clean control and can load VLC2SS
  unexpectedly.

## Things That Passed

- `swift test --package-path extras/vlc2ss/vlc2ssgui`: 116 tests passed.
- Stable package build and smokes passed:

```text
scripts/build-stable-vlc3-package.sh --source /private/tmp/vlc2ss-stable-vlc/vlc-3.0.23 --no-archive
stable_package_status=ok
stable_package_file_smoke_bytes=5949520
stable_package_file_smoke_frames=47980
```

- Stable package symbol check passed after the fix:

```text
nm -m build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib |
  rg "\(undefined\) external _vlc2ss_"
# no output
```

- Fixture-only crash matrix after the symbol fix:

```text
scripts/run-vlc2ss-crash-matrix.sh --duration 5 --no-default-media
case_count=4
crash_report_count=0
stable_ignore_config_safe_stereo exit_code=0
stable_ignore_config_safe_7_1 exit_code=0
```

- Full crash matrix after the symbol fix:

```text
scripts/run-vlc2ss-crash-matrix.sh --duration 12
case_count=9
crash_report_count=0
```

- Repo smoke checklist passed:

```text
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
PASS: VLC2SSGUI headless smoke checklist
```

- The stable smoke validates both:
  - 7.1 safe attach with preview-only monitor diagnostics.
  - file backend rendering to 31-channel FL32 output.

## Things That Did Not Prove The User Path

- The successful package smoke uses dummy/no-media-library style launch
  conditions and bounded process supervision. It proves the plugin can survive
  the 7.1 media start path, but it does not prove every VLC GUI media-start and
  flush/drain lifecycle path.
- The available Apple `.ips` report is close but not exact for the user run.
  It is useful because it shows `libvlc2ss_plugin.dylib` and
  `Flush -> DrainNow`, but it came from a Codex-supervised VLC process.
- The actual `22:40` user crash has Breakpad/system-log evidence but no fresh
  Apple stack report.

## Recommended Next Fix

The immediate crash fix is implemented. The next hardening work should focus on
keeping the stable package and manual VLC environment honest:

1. Keep the `nm -m` unresolved internal symbol guard in
   `scripts/build-stable-vlc3-package.sh`.
2. Keep `scripts/run-vlc2ss-crash-matrix.sh` as the stable VLC 3 crash
   regression lane, separate from the `build-v2` development smoke checklist.
3. Reset or isolate VLC preferences for manual tests:

```text
~/Library/Preferences/org.videolan.vlc/vlcrc currently has aout=vlc2ss
```

For clean control runs, either remove/comment that line or launch VLC with
explicit `--aout` and isolated config/cache paths.
4. Optionally reconfigure a Meson test build that registers
   `test_modules_audio_output_vlc2ss`, then run the new monitor-discard C
   assertion directly. The current `build-v2` tree does not register that test
   executable.

## Current Answer To "What Is The Problem?"

The immediate user-visible crash was caused by the stable VLC 3 package omitting
`vlc2ss_monitor_backend.c` while still allowing unresolved internal symbols.
VLC could load VLC2SS and start playback, but when VLC 3 called
`flush(wait=true)`, `DrainNow` called the missing monitor backend discard
function through a null dynamic lookup and crashed at `pc=0`.

The second confirmed problem is that VLC's own preferences still persist
`aout=vlc2ss`, so manually opened VLC is not clean VLC anymore unless launched
with explicit control arguments or isolated preferences.
