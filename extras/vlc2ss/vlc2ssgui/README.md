# VLC2SSGUI

`VLC2SSGUI` is the repo and bundle name for VLC2SS Control, the standalone
native macOS monitor for the VLC `vlc2ss` audio-output module. VLC remains the
media player and transport frontend; this app observes local telemetry,
inventories installed renderer JSON assets, exposes operator diagnostics, and
can request the minimal local renderer-mode control commands when the provider
publishes a control socket.

The app is an operator workbench, not a player. It does not open media files, own transport, or prove physical Sonic Sphere hardware output.

The Main tab separates the decoded input, renderer, Monitor output, and Sonic
Sphere output routes. Null/file backend playback is labeled Preview Only, and a
guarded CoreAudio stream-open state is still not physical Sonic Sphere proof.
Monitor is always shown as a stereo Dolby Lo/Ro confidence downmix, not as
channels 1 and 2.

## Current Validation

As of 2026-06-08, the full headless checklist passes from the repo root:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
```

This covers Swift tests, deterministic app bundle creation, file-backend output,
`equal_mono_31` telemetry, renderer-mode control, and 5.1 renderer/mismatch
smokes. It is not hardware-output proof.

## Fresh Developer Quick Start

From the repo root:

```sh
cd extras/vlc2ss/vlc2ssgui
swift test
Scripts/build-app-bundle.sh
Scripts/open-vlc2ssgui.sh
```

The open script rebuilds the bundle and opens the repo-built app, not an installed copy.

## Build And Package

From this directory:

```sh
swift build
swift test
```

To create the deterministic app bundle:

```sh
Scripts/build-app-bundle.sh
```

The bundle is written to:

```text
extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app
```

The build script copies the renderer pack into:

```text
VLC2SSGUI.app/Contents/Resources/renderers
```

from:

```text
modules/audio_output/vlc2ss/renderers
```

## Launch

```sh
Scripts/open-vlc2ssgui.sh
```

The app can launch with no VLC provider running. In that state Main and Diagnostics show `no_provider`, while Settings still lists renderer inventory from the renderer pack copied into the app bundle by the build script.

## Automated Headless Smokes

These checks do not require Sonic Sphere hardware. They validate the package, VLC decode path, renderer selection, local control socket, rendered 31-channel file output, timing counters, and telemetry publication.

VLC 4 / `build-v2` note: any `build-v2` command in this section is a
deprecated VLC 4 development-harness example. It is retained only for
historical regression context and must not be treated as stable VLC 3.0.23
packaging, install, distribution, or `/Applications/VLC.app` proof.

```sh
Scripts/run-smoke-checklist.sh
```

Equivalent individual commands:

```sh
swift test
Scripts/build-app-bundle.sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_first_smoke.sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_renderer_control_smoke.sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_5_1_smoke.sh
```

The renderer-control smoke proves `set_renderer_mode auto` and `restart_output_if_required` through the provider-local Unix socket, then checks telemetry for the auto-selected `stereo_2_0` renderer.

## Manual GUI Smoke Checklist

No-provider GUI smoke:

```sh
Scripts/open-vlc2ssgui.sh
```

Expected: Main shows `no_provider`, transport is not moving, Output 1 Monitor
defaults to `System Default`, Output 2 Sonic Sphere shows `not set` unless Dante
Virtual Soundcard is available, Renderer Mode is disabled/read-only, and
Diagnostics still lists bundled renderers.

Equal-mono telemetry smoke:

The following `build-v2` paths are deprecated VLC 4 harness-only examples.

```sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh
../../../build-v2/bin/vlc2ss-telemetry-dump --json --once
```

Expected: the GUI agrees with `vlc2ss-telemetry-dump --json --once` on status,
provider ID, renderer ID `equal_mono_31`, backend name, sample rate, input/output
channel counts, rendered-frame trend, and level activity trend. Production is
labeled Preview Only for null/file backend playback.

Extended headless all-mono meter proof:

The following `build-v2` path is deprecated VLC 4 harness-only coverage.

```sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
RUNS=25 \
LONG_RUNS=3 \
bash ../../../modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh
```

Expected: every deterministic fixture and repeated playback iteration reports
31 equal `equal_mono_31` output meter channels through the telemetry reader, and
file-backend raw output exactly matches the all-mono renderer math before the
passing raw artifact is compressed to `output.f32.gz`. This is the headless
proof behind the GUI's expected all-mono meter behavior; it does not prove GUI
drawing, CoreAudio, Dante, or physical Sonic Sphere output.

Auto-stereo control smoke:

The following `build-v2` path is deprecated VLC 4 harness-only coverage.

```sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_renderer_control_smoke.sh
```

Expected: the smoke ends with auto-selected `stereo_2_0` telemetry. In a live app attached to the active provider, switching Renderer Mode between `Automatic` and `All Mono` should show pending only until telemetry confirms the active renderer.

Stale-provider smoke:

The following `build-v2` path is deprecated VLC 4 harness-only coverage.

```sh
VLC2SS_BUILD_DIR="$(cd ../../.. && pwd)/build-v2" \
  bash ../../../modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh
```

Expected: while playback is active, the GUI shows active transport. After the smoke exits and the heartbeat ages out, the GUI should move to stale/no-provider state instead of pretending transport is still live.

Diagnostics copy smoke:

```sh
Scripts/open-vlc2ssgui.sh
```

Expected: open Diagnostics, click `Copy Diagnostics`, and paste into a text editor. The pasted text should start with `VLC2SSGUI Diagnostics`, include telemetry and renderer inventory, include `input_layout_name` when VLC has published it, and explicitly mark unavailable schema-v2 fields instead of omitting them.

## Hardware Boundary

The null and file backends are development proof only. They validate VLC decode, renderer selection, 31-channel rendered PCM, timing counters, and telemetry publication. They do not prove physical Sonic Sphere hardware output.

## Auto Output

VLC2SSGUI exposes one operator launch action: `Start VLC2SS`. The app starts
the local monitor path immediately when Output 1 is valid, publishes telemetry
and meters during playback, and validates Output 2 for Sonic Sphere production
in the background.

Normal GUI start launches VLC with:

```text
--aout=vlc2ss
--vlc2ss-output=coreaudio
--vlc2ss-enable-coreaudio-output
--vlc2ss-enable-physical-monitor-output
```

Output 2 is guarded independently from Output 1. If Output 2 is not selected,
unavailable, on the wrong sample rate, or otherwise rejected by the production
probe gate, local monitor playback and meters continue while Sonic Sphere
output remains blocked. Settings should show the exact fix, such as
`Output 2 not selected` or `Set Output 2 to 48 kHz`, without exposing manual
Safe Attach, Probe Route, or Enable Physical controls.

Changing the Output 2 device or production channel range invalidates the prior
probe result. The app should rerun the production check automatically.

Developer validation:

```sh
swift test --package-path extras/vlc2ss/vlc2ssgui
scripts/verify-stable-vlc-baseline.sh --require-pristine-app
```

Manual validation: open the repo-built app, click `Start VLC2SS`, verify Output
1 local monitor audio and all VU meters with Output 2 unset, then select Output
2 and confirm Sonic Sphere status advances only after the automatic production
check passes. If VLC vanishes, inspect the launched process and recent logs with
`ps` and `log show`; do not copy plugins or helper files into
`/Applications/VLC.app`.

## Renderer Inventory

Diagnostics reads renderer JSON from the bundled renderer snapshot. It also adds built-in `equal_mono_31`, which is not a packaged renderer JSON file.

## Settings And Active Profile

Settings creates and edits the active route profile at:

```text
~/Library/Application Support/VLC2SS/active-profile.json
```

Settings edits persisted output, VU style, and built-in Orbisonic-family theme
preferences. Output 1 Monitor defaults to `System Default` and is always a
stereo downmix. Output 2 Sonic Sphere defaults to the CoreAudio device whose
name contains `Dante Virtual Soundcard`; if none is present, it is saved and
shown as `not set`.

The active profile records renderer mode, production CoreAudio device UID/name
snapshot, production channel range, monitor CoreAudio device UID/name snapshot,
monitor channel range, downmix policy, and route policy flags. The monitor
downmix policy is `dolby-loro-minus3db-v1`: mono duplicates to L/R, stereo
passes through, 5.1 folds C and surrounds at -3 dB, 7.1 first folds side/rear
surrounds into the Lo/Ro path, and LFE is excluded. The app also supports
`VLC2SS_ACTIVE_PROFILE_PATH` and
`VLC2SS_APPLICATION_SUPPORT_DIR` for test and packaged-run overrides.

Profile saves are route-contract validated. Production must have a nonzero
channel range. Monitor must also have a nonzero range, and Production/Monitor
ranges cannot overlap on the same CoreAudio device UID. Pick a separate monitor
device, or use a non-overlapping same-device channel range.

This is persistent control-app configuration. The VLC plugin now reads the
profile at startup and exposes a local `reload_active_profile` control command
that can mark restart-required before `restart_output_if_required`. `default`
and `coreaudio` backend starts are fail-closed after the production probe unless
the explicit CoreAudio output gate is enabled. A ready probe with the gate off is
still blocked as `coreaudio_output_disabled`; with the gate on, the backend
builds a writer contract, prepares an interleaved FL32 CoreAudio adapter, and
re-verifies the selected device UID, nominal sample rate, and output stream
channel capacity immediately before stream start. The CoreAudio IOProc drains
rendered frames from the owned handoff ring, writes only the selected production
channel range, zero-fills unmanaged channels and underrun frames, and keeps
callback reads bounded. Physical route proof remains future work. A dry-run
backend object path can feed the same handoff through backend write/flush/drain
ops for tests and staging. Telemetry schema v6 exposes the handoff readiness,
available/capacity frames, write/read counts, callback counts,
accepted/rejected frame totals, overrun/underrun frame totals, selected
CoreAudio UID, profile name snapshot, actual device name, device channel
capacity, configured output range, nominal sample rate, and format facts to the
GUI diagnostics bundle.

Diagnostics includes `Route Test`. It can request production output 1-31, all
spatial outputs, Sub/LFE, and Monitor L/R through the provider-local control
socket. In the current backend it reports route-test readiness plus the
route-walk proof envelope: expected route, channel index/range, start/stop
timestamps, result, low-level flag, and operator-gate status. `Physical` stays
`not run`; null/file validation is still not physical Sonic Sphere output proof.
Monitor L/R route tests report `monitor_disabled` when the active profile has
Monitor Output off and `monitor_preview_only_no_physical_backend` when Monitor
Output is enabled but no physical monitor backend exists.

The diagnostics bundle still includes provider IDs, route facts, renderer
inventory, logs, backend dry-run counters, and requested-vs-actual CoreAudio
device facts from telemetry schema v6. Those support details are not exposed as
Settings trays.

## Current Schema Limits

The current app ships against telemetry schema v6. Diagnostics reads VLC's
detected input layout name, production/monitor route facts, dry-run backend
handoff counters, CoreAudio device identity/facts, and Monitor L/R preview
levels from telemetry. Monitor L/R is a telemetry-only decoded-stream Dolby
Lo/Ro downmix preview until a separate monitor backend exists; it does not prove
physical monitor output. Diagnostics still marks the following fields
unavailable instead of guessing:

- renderer source
- target topology ID from telemetry
- backend state enum
- pause, flush, and drain counters
- shared-memory name

Those fields should be added only through a deliberate telemetry schema slice.
