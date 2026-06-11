# VLC2SS Audio Output

## Terminology

- `VLC2SS` names this repository's VLC audio-output software.
- `vlc2ss` is the VLC module, CLI option, schema, path, and artifact prefix.
- `Sonic Sphere` means the physical sphere, hardware, venue, or deployment target.
- `VLC2SS renderer pack` means the in-tree renderer JSON/Markdown/software assets.

`vlc2ss` is a VLC audio output module. VLC still owns media opening,
playlist behavior, demuxing, decoding, seeking, video, subtitles, and playback
controls. This module receives decoded interleaved PCM in VLC's audio-output
path, renders it through bundled Orbisonic renderer definitions, and writes
31-channel `30.1` float PCM to a physical Sonic Sphere backend.

This is intentionally not an audio filter: the final physical Sonic Sphere render target
is 31 channels, and ordinary platform audio outputs should not be taught a
private 30.1 layout.

The module also supports a static SpatGRIS MBAP kernel package path via
`--vlc2ss-kernel`. When this option is set, VLC decoded PCM is rendered
through the package's `runtime/matrix.f32` using VLC's internal channel order.
See [`SPATGRIS_MBAP_KERNEL.md`](SPATGRIS_MBAP_KERNEL.md).

## Renderer Assets

The full Orbisonic renderer tree is vendored in:

```sh
modules/audio_output/vlc2ss/renderers
```

The pinned source commit and local differences are recorded in
`modules/audio_output/vlc2ss/renderers/PROVENANCE.md`. Refreshes must update
that file before the renderer pack is used for stable deployment work.

Refresh it from upstream with:

```sh
rm -rf /tmp/Orbisonic
git clone https://github.com/Sonic-Sphere/Orbisonic.git /tmp/Orbisonic
rsync -a --delete /tmp/Orbisonic/renderers/ modules/audio_output/vlc2ss/renderers/
```

Renderer specs use this filename pattern:

```text
<renderer_id>/<renderer_id>.renderer.json
```

Examples:

```text
5_1/5_1.renderer.json
stereo_2_0/stereo_2_0.renderer.json
7_1_4/7_1_4.renderer.json
```

## Build

This branch contains VLC 4.x/Meson development history. VLC 4.x builds,
including `build-v2`, are deprecated for install, packaging, and distribution.
They may be used only as legacy development/regression context. Do not copy a
VLC 4.x-built `libvlc2ss_plugin.dylib` into `/Applications/VLC.app`.
Do not copy any VLC2SS payload into `/Applications/VLC.app`; the installed app
must stay pristine and signed. Development and smoke tests load VLC2SS through
explicit `VLC_PLUGIN_PATH` / `VLC_DATA_PATH` overlays.

For install work, build `vlc2ss` against the current stable desktop VLC
headers/API/ABI. As of 2026-06-11, that target is the installed stable
`/Applications/VLC.app` version, VLC 3.0.23.

Before packaging or install work, verify the stable baseline:

```sh
scripts/verify-stable-vlc-baseline.sh \
  --require-source \
  --require-pristine-app \
  --source /path/to/vlc-3.0.23
```

Then run the stable source/API compile smoke:

```sh
scripts/smoke-stable-vlc3-source.sh --source /path/to/vlc-3.0.23
```

The smoke copies the VLC2SS plugin sources and helper translation units into a
temporary VLC 3 source layout, generates the release `libvlc_version.h` header,
and compiles against the VLC 3.0.23 headers. It proves source/API
compatibility; it does not link a plugin, build a VLC app bundle, regenerate a
plugin cache, or prove install/package behavior.

2026-06-11 stable source used for the local smoke:

```text
https://download.videolan.org/pub/videolan/vlc/last/vlc-3.0.23.tar.xz
sha256 e891cae6aa3ccda69bf94173d5105cbc55c7a7d9b1d21b9b21666e69eff3e7e0
```

Without a matching stable source tree and a passing stable source/API smoke,
deployment is not build-ready. This checkout's `4.0.0-dev` source and
`build-v2` output remain legacy regression context only.

## Install And Distribution

VLC plugins are not portable loose binaries. Distribute `vlc2ss` with the exact
VLC/libvlc build it was compiled against, installed in VLC's normal plugin
directory with a fresh plugin cache. For the current stable app, that means a
VLC 3.0.23-compatible build. `build-v2` and any VLC 4.x plugin dylib are
explicitly deprecated for install.

For the stable desktop macOS VLC 3.0.23 app, build the app-overlay package:

```sh
scripts/build-stable-vlc3-package.sh --source /path/to/vlc-3.0.23
```

This builds a VLC 3 module-entry bundle from the local VLC2SS sources against
the stable VLC 3.0.23 headers, stages the matching app layout under
The stable package builder writes `build/vlc2ss-stable-package/`,
writes `build/vlc2ss-stable-package.tar.gz`, and runs local null/file smokes
through the matching stable `/Applications/VLC.app` as a pristine executable.
The smokes load the staged plugin and renderer pack through `VLC_PLUGIN_PATH`
and `VLC_DATA_PATH`, write 31-channel `FL32`, and verify frame-aligned
near-one-second output.

```text
build/vlc2ss-stable-package/
  VLC2SS-STABLE-PACKAGE-MANIFEST.txt
  VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib
  VLC.app/Contents/MacOS/share/vlc2ss/renderers/
  VLC.app/Contents/MacOS/share/lua/extensions/VLC2SS.lua
  VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump
```

The manifest records the stable VLC source, matching app, plugin sha256,
VLC 3 module entry point (`_vlc_entry__3_0_0f`), renderer provenance sha256,
and cache-generation status. The script rejects a built plugin that exposes a
deprecated VLC 4 module entry point.

If a matching `vlc-cache-gen` is available, pass it explicitly:

```sh
scripts/build-stable-vlc3-package.sh \
  --source /path/to/vlc-3.0.23 \
  --cache-gen /path/to/matching/vlc-cache-gen \
  --require-cache
```

The current official macOS VLC 3.0.23 app bundle does not ship
`vlc-cache-gen`; in that case the package builder records
`cache_status=skipped_missing_vlc_cache_gen` and still runs dynamic-discovery
null/file smokes. Use `--require-cache` for installer/release gates that must
produce `plugins.dat`.

The GUI is not bundled by the package script. Build the matching operator app
with:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/build-app-bundle.sh
```

Use the stable deployment runbook for operator handoff, evidence capture,
rollback, and the separation between local proof and physical site proof:

```text
doc/vlc2ss-stable-deployment-runbook.md
```

The legacy staged prefix installer remains available only for this branch's
deprecated VLC 4.x regression context:

```sh
modules/audio_output/vlc2ss/tools/install_vlc2ss_prefix.sh
```

It fails closed on this `4.0.0-dev` checkout unless
`VLC2SS_ALLOW_DEPRECATED_VLC4_PREFIX_BUILD=1` is set explicitly. That override
is only for local legacy regression work and must not be used for packages,
installers, distribution archives, or `/Applications/VLC.app`.

The staged overlay layout is:

```text
VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib
VLC.app/Contents/MacOS/share/vlc2ss/renderers/
VLC.app/Contents/MacOS/share/lua/extensions/VLC2SS.lua
VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump
```

Do not place that layout inside `/Applications/VLC.app`. Use it as an external
overlay with `VLC_PLUGIN_PATH` and `VLC_DATA_PATH`. Any release package image
that intentionally owns its own VLC bundle must regenerate `plugins.dat` with
the matching `vlc-cache-gen` from the same VLC build.

For the first operator smoke test, use the scripted file-backend lane:

```sh
bash modules/audio_output/vlc2ss/tools/run_first_smoke.sh
```

This builds the local `vlc2ss` plugin and `vlc-static`, generates a
deterministic one-second stereo WAV fixture under `build/vlc2ss-first-smoke`,
runs VLC with `--aout=vlc2ss --vlc2ss-output=file`, and verifies that
the file backend wrote one second of 31-channel `FL32` output.

Set `VLC2SS_BUILD_DIR=/absolute/path/to/build` to run smoke scripts against a
specific configured build directory.

## In-VLC Monitor

`VLC2SS Monitor` is a small VLC Lua extension for operator visibility inside
VLC. It shows a two-sentence description, active status, provider ID, renderer,
backend, input/output channel counts, rendered-frame counters, timing reports,
telemetry drops, and local registry paths.

After installing the extension and restarting VLC, open it from VLC's
Extensions menu as `VLC2SS Monitor`. When playback is idle it reports no active
provider; once playback starts with the `VLC2SS audio output` module selected,
it reads the plugin's local telemetry and registry state.

For the first multichannel layout proof, run:

```sh
bash modules/audio_output/vlc2ss/tools/run_5_1_smoke.sh
```

This generates a deterministic one-second 5.1 float32 WAV fixture, verifies that
the `5_1` renderer writes one second of 31-channel `FL32` output, then verifies
that forcing the same 5.1 input through the `7_1` renderer fails before writing
rendered audio.

For the real-time telemetry proof, configure a build directory and run:

The `build-v2` setup below is a deprecated VLC 4 development-harness example.
It is retained only as historical regression context. Stable install,
packaging, distribution, and `/Applications/VLC.app` work must target the
current stable VLC 3.0.23-compatible build instead.

```sh
meson setup build-v2 --buildtype debug -Dlua=disabled -Dtests=disabled
bash modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh
```

Set `VLC2SS_BUILD_DIR=/absolute/path/to/build` to use a different configured
build directory. The script uses a headless libVLC helper on macOS so it can
exercise VLC demux/decode and the `vlc2ss` audio-output module without relying
on the Darwin app interface. It verifies that the built-in `equal_mono_31`
renderer writes interleaved 31-channel `FL32` output and that live telemetry
publishes rendered-frame and level progress while playback is active.

For the local renderer-mode control proof, run:

The `build-v2` path here is likewise deprecated VLC 4 harness-only coverage.

```sh
VLC2SS_BUILD_DIR=/absolute/path/to/build-v2 \
    bash modules/audio_output/vlc2ss/tools/run_renderer_control_smoke.sh
```

This starts playback in `equal_mono_31`, connects to the provider's local Unix
socket control channel, verifies `set_renderer_mode equal_mono_31`, edits an
active profile to request automatic renderer selection, sends
`reload_active_profile`, requests `restart_output_if_required`, and verifies
that telemetry returns with the auto-selected exact VLC renderer, for example
`vlc_stereo` for VLC's `Stereo` bitmap layout.

## Active Profile

At startup the plugin reads the same active profile JSON edited by
VLC2SS Control:

```text
~/Library/Application Support/VLC2SS/active-profile.json
```

Use `--vlc2ss-active-profile=/absolute/path/active-profile.json` or
`VLC2SS_ACTIVE_PROFILE_PATH=/absolute/path/active-profile.json` to override the
default path for tests and staged installs. Missing default profiles are
ignored, but an explicitly configured missing or invalid profile fails clearly.

The current backend applies profile renderer mode, production channel range,
production CoreAudio device UID/name snapshot, monitor device UID/name snapshot,
and monitor downmix policy to runtime configuration and telemetry. Monitor is
currently a telemetry-only stereo downmix route; no physical monitor backend is
started in this slice. Monitor telemetry reports `disabled` when the active
profile disables monitor output and `preview-only` when enabled without a
physical backend. `--vlc2ss-output=default` and
`--vlc2ss-output=coreaudio` run the
CoreAudio production probe, log the capability state, and fail closed unless the
explicit CoreAudio output gate is enabled and the selected device identity,
channel capacity, sample rate, and stream format facts are proven immediately
before stream start. Null/file backends remain preview/development routes.

Active profiles are route-contract validated before use. Production must have a
nonzero channel range. Monitor must also have a nonzero channel range, and
Production/Monitor may not overlap when they target the same CoreAudio device
UID. Use a different monitor device or a non-overlapping channel range for
same-device preview routing.

During playback, the local control socket accepts `reload_active_profile`.
That command reloads the JSON profile and marks `restart_required=1` when the
new profile differs from the active output configuration. It does not restart
playback by itself; the separate `restart_output_if_required` command remains
the VLC-safe restart gate.

The same control socket accepts `route_test <target>` for route-test readiness
checks. Supported targets are `production_1` through `production_31`,
`production_all_spatial_low`, `production_sub_lfe`, and `monitor_lr`. The
current implementation validates the active route/channel selection and returns
an auditable low-level route-walk envelope: target, expected route, channel
index/range, start/stop timestamps, result, operator-gate status, and
`physical_proof=0`. It does not synthesize tones or open a physical CoreAudio
route yet. `physical_proof` must remain false until an explicitly approved
route/channel walk or equivalent site validation gate passes.
`monitor_lr` returns `monitor_disabled` when monitor output is disabled and
`monitor_preview_only_no_physical_backend` when enabled without a physical
monitor backend.

For CoreAudio deployment staging, the socket also accepts
`probe_production_route` and `probe_monitor_route`. On macOS these query the
selected CoreAudio device UID without opening an output stream or changing
system audio, then report device identity, output channel capacity, nominal
sample rate, stream buffer count, maximum channels per CoreAudio buffer, sample
rate agreement, and whether the active profile's production or monitor range is
capability-ready. These are capability probes only and still return
`physical_proof=0`; a ready format-facts result does not prove that a physical
write path or site route test has passed.

The socket also accepts `backend_diagnostics`. It snapshots the active backend's
diagnostic counters and flags, including dry-run handoff readiness, queue
capacity/available frames, write/read counts, callback counts, accepted/rejected
frames, overrun/underrun frame totals, selected CoreAudio device UID, profile
name snapshot, actual current device name, device channel capacity, configured
output channel range, nominal sample rate, and format-facts readiness. File/null
backends report diagnostics as unavailable; the command is read-only and does
not open CoreAudio.

The `default`/`coreaudio` backend is guarded by
`--vlc2ss-enable-coreaudio-output`. A ready production probe with that gate set
false reports `coreaudio_output_disabled`. With the gate set true, the backend
builds a writer contract from the probe and active profile, prepares an
interleaved FL32 CoreAudio writer adapter description with sample rate, channel
range, max callback block frames, bytes per frame, max block bytes, and
AudioStreamBasicDescription-compatible fields, then re-verifies the actual
CoreAudio device UID, nominal sample rate, and output stream channel capacity
before creating and starting an IOProc. The IOProc drains the preallocated
handoff ring, writes only the selected production channel range, zero-fills
unmanaged channels and underrun frames, and keeps callback reads bounded by
`--vlc2ss-max-block-frames`. The runtime continues to report
`physical_proof=0`, so a successful local stream open and callback write path is
not site route proof. The dry-run backend object path and backend diagnostics
remain available for tests and producer/callback staging.

## Run

Null backend, useful for timing and lifecycle validation:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-output=null \
    --vlc2ss-renderer=auto \
    sample_stereo.wav
```

File backend, raw interleaved `FL32` with 31 channels:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-output=file \
    --vlc2ss-output-file=/tmp/vlc2ss-rendered-f32-31ch.raw \
    --vlc2ss-renderer=stereo_2_0 \
    sample_stereo.wav
```

Built-in plumbing renderer for smoke tests:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-output=file \
    --vlc2ss-output-file=/tmp/vlc2ss_equal_mono_31.f32 \
    --vlc2ss-renderer=equal_mono_31 \
    sample_stereo.wav
```

`equal_mono_31` averages all decoded input channels per frame and writes the
same mono value to all 31 outputs. It is only a deterministic plumbing renderer
for VLC decode, backend, timing, and telemetry validation.

Explicit renderer mismatch check:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-output=null \
    --vlc2ss-renderer=7_1 \
    sample_5_1.wav
```

The last command should fail at stream start if VLC decoded six channels.

Static kernel package:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-output=file \
    --vlc2ss-kernel=/absolute/path/to/kernel.sskernel \
    sample_5_1.wav
```

Kernel packages are validated at stream start. Layout or role-order mismatches
fail before rendering.

`default` and `coreaudio` are reserved for real physical CoreAudio output. They
do not silently fall back to `null`: with the explicit CoreAudio output gate off
they fail closed after the production probe, and with the gate on they fail
closed before stream start unless the selected device and format facts can be
proven.

## Output Ordering

Rendered output is interleaved `FL32` with 31 channels:

```text
outputs 0..29 = dome speakers 1..30
output 30 = sub / LFE
```

Renderer JSON kernel gain targets are dome speaker IDs `1..30`; the loader
converts them to output indexes `0..29`. LFE and bass management route to output
index `30`.

## Options

```sh
--vlc2ss-renderer=auto
--vlc2ss-renderer-root=/absolute/path/to/renderers
--vlc2ss-target=/absolute/path/to/sphere-fey-30.1.json
--vlc2ss-kernel=/absolute/path/to/kernel.sskernel
--vlc2ss-output=null|file|default|coreaudio
--vlc2ss-output-file=/absolute/path/to/rendered-f32-31ch.raw
--vlc2ss-latency-ms=auto
--vlc2ss-enable-coreaudio-output=false
--vlc2ss-debug=false
--vlc2ss-dump-input-pcm=false
--vlc2ss-dump-rendered-pcm=false
--vlc2ss-max-block-frames=8192
--vlc2ss-stereo-angle-degrees=90
```

For MVP, `stereo_2_0` accepts only the bundled 90 degree static renderer.

## Real-Time Path Rules

The VLC audio callback path is `Play()`. Treat every function reachable from
`Play()` as real-time-sensitive. It may do only bounded sample conversion,
bounded rendering, bounded level-stat calculation, nonblocking preallocated
ring/queue pushes, VLC block release, counter updates, and timing accounting.

Do not add allocation/free, file I/O, network I/O, logging/printing, JSON work,
renderer JSON loading, provider registry or shared-memory setup, blocking locks,
thread creation/join, dynamic plugin loading, or UI calls to this path. Allocate
scratch buffers, rings, backend state, telemetry queues, and publisher state in
`Start()` or earlier. Stop-time flushing and thread joins belong outside
`Play()`.

The `file` backend is the real-time-safe file lane: `Play()` writes only to a
preallocated SPSC ring, and a writer thread performs disk I/O. This tree does
not provide a separate offline non-real-time file backend.

## Telemetry

`vlc2ss` publishes local read-only telemetry when the output path has 31
channels. The snapshot schema is fixed-size (`VLC2SS_TELEMETRY_SCHEMA_VERSION`
6) and includes renderer/backend identity, decoded input/output channel counts,
production/monitor route facts, rendered frame counters, file-ring overrun
counters, dry-run backend handoff diagnostics, selected-vs-actual CoreAudio
device facts, and raw per-channel peak/RMS/sample-count level data. Telemetry
also publishes Monitor L/R levels from the preview-only
`dolby-loro-minus3db-v1` downmix of the decoded VLC stream. Mono duplicates to
L/R, stereo passes L/R through, 5.1 folds C and surrounds at -3 dB, 7.1 folds
side/rear surrounds into the Lo/Ro path, and LFE is excluded. That path does not
open a monitor backend, write to a monitor device, or prove physical monitor
output. This is level telemetry for smoke tests and simple bars; it is not LUFS,
true-peak, or production metering.

The provider registry lives under:

```text
$TMPDIR/vlc2ss/vlc-providers
```

The publisher first uses POSIX shared memory. If `shm_open()` is denied by a
managed local sandbox, it falls back to a local file-backed `mmap` segment in the
same registry. Readers use the provider registry and do not need to know which
mapping type backed a provider.

Telemetry CLI:

The `build-v2/bin/vlc2ss-telemetry-dump` examples below are deprecated VLC 4
harness paths retained for historical development context. Stable deployment
must use the matching helper built with the VLC 3.0.23-compatible package.

```sh
build-v2/bin/vlc2ss-telemetry-dump --once
build-v2/bin/vlc2ss-telemetry-dump --json --once
build-v2/bin/vlc2ss-telemetry-dump --watch --interval-ms 100
build-v2/bin/vlc2ss-telemetry-dump --provider <provider-id-or-shm-name> --json --once
```

## Extended All-Mono Meter Regression

Use the extended headless regression when the question is whether VLC/libVLC,
the `vlc2ss` audio output, the `equal_mono_31` renderer, file/null backends,
telemetry publication, and telemetry reader agree over repeated playback runs:

This command is deprecated VLC 4 harness-only coverage.

```sh
VLC2SS_BUILD_DIR="$PWD/build-v2" \
RUNS=25 \
LONG_RUNS=3 \
bash modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh
```

The regression writes artifacts under
`build-v2/vlc2ss-all-mono-meter-regression/`, including deterministic fixtures,
per-iteration logs, telemetry NDJSON, verified file-backend raw output
compressed as `output.f32.gz` after passing verification, and aggregate
`summary.json` / `summary.md`. The harness uses a test-local active profile
with `renderer_mode` set to `equal_mono_31`, so it does not depend on the
user's current GUI profile. It uses only `file` and `null` backends, never
selects `default` or `coreaudio`, does not launch `vlc2ssgui`, and does not
claim hardware, Dante, CoreAudio, or physical Sonic Sphere output proof.
Failures are normalized to the headless investigation categories
`channel_map_mismatch`, `wrong_renderer`, `monitor_source_mismatch`,
`fake_vu_activity`, `meter_publish_churn`, `diagnostics_render_cost`,
`headless_playback_failure`, `telemetry_stalled`, or
`manual_visual_review_required`; the per-iteration JSON keeps the lower-level
internal classification when it differs.

## Manual Test Plan

```sh
vlc --aout=vlc2ss --vlc2ss-output=null sample_stereo.wav
vlc --aout=vlc2ss --vlc2ss-output=file --vlc2ss-renderer=stereo_2_0 sample_stereo.wav
vlc --aout=vlc2ss --vlc2ss-output=file --vlc2ss-renderer=equal_mono_31 sample_stereo.wav
vlc --aout=vlc2ss --vlc2ss-output=null --vlc2ss-renderer=5_1 sample_5_1.wav
vlc --aout=vlc2ss --vlc2ss-output=null --vlc2ss-renderer=7_1 sample_5_1.wav
```

Timing checks:

1. Start video playback with `--vlc2ss-output=null`.
2. Confirm VLC does not stall due to missing timing reports.
3. Start video playback with `--vlc2ss-output=file`.
4. Pause and resume several times.
5. Seek forward and backward.
6. Confirm flush boundaries do not leave stale queued audio.
7. On a real physical Sonic Sphere backend, run a 30-minute A/V sync test.

## Known Limitations

- No object-audio metadata path.
- Static kernel packages require a trusted imported matrix; the VLC module does
  not compute MBAP gains yet.
- Auto-detection covers every VLC-named bitmap layout from
  `aout_FormatPrintChannels()` and fails closed on `Unknown-chan-mask`.
- Ambisonics requires VLC spatialaudio conversion to bitmap 7.1 before it
  reaches the VLC2SS renderer path.
- No real physical Sonic Sphere backend is linked in this tree.
- Sonic Sphere hardware and Dante acceptance are not covered by the automated
  smoke tests in this tree.
- The dome speakers are not high-passed; sub feed is bass-managed with two
  cascaded one-pole low-pass filters.
