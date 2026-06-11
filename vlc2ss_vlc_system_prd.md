# Product Requirements Document: VLC2SS Playback System

Status: top-level draft PRD with v0.1 local validation
Date: 2026-06-08
Repository: VLC source tree with in-tree `vlc2ss` audio output module

Release and deployment baseline:

- VLC2SS v1 is an expert-only, one-off, site-specific deployment.
- There is no signed package, notarized installer, App Store build, or public
  self-service installation path in scope for v1.
- The expected installer is a developer, audio engineer, or site technician who
  can build, place, configure, and validate the VLC2SS module and companion app
  manually.
- The deployment target remains a stable desktop VLC baseline, currently VLC
  3.0.23, not the local 4.0-dev implementation checkout.
- The user's `/Applications/VLC.app` was verified on 2026-06-10 as VLC 3.0.23
  and is the current stable install target.
- The deliverable is a matching VLC build/app that carries `libvlc2ss_plugin`
  in the normal VLC plugin directory with a regenerated plugin cache.
- VLC 4.x builds, including `build-v2`, are deprecated for install, packaging,
  and distribution.
- Do not copy a 4.x-built plugin into a 3.0.x app.
- Install success is not defined by files existing on disk. Install success
  requires local smoke validation and site-specific route validation.

Expert deployment flow:

1. Build or obtain the VLC 3.0.23-compatible VLC2SS branch.
2. Confirm the `vlc2ss` audio output module builds and registers.
3. Place the module into the selected matching VLC build/app.
4. Regenerate the VLC plugin cache when required.
5. Place renderer/kernel assets in the configured renderer root.
6. Launch VLC with `--aout=vlc2ss` using the null backend.
7. Validate renderer selection and telemetry.
8. Validate file-backend output.
9. Configure the CoreAudio production output device.
10. Configure the optional monitor output device.
11. Run the production route/channel test at low level.
12. Save deployment notes for that machine and route.

Related documents:

- `vlc2ss_vlc_aout_codex_work_package.md`
- `vlc2ss_spatgris_mbap_kernel_codex_spec.md`
- `vlc2ss_monitor_app_prd.md`
- `vlc2ssgui_codex_work_package.md`
- `modules/audio_output/vlc2ss/README.md`
- `modules/audio_output/vlc2ss/SPATGRIS_MBAP_KERNEL.md`

## Terminology

- `VLC2SS` names this repo, playback system, and VLC audio-output plugin.
- `vlc2ss` is the CLI/module/schema/path prefix.
- `vlc2ssgui` names the standalone monitor app.
- `VLC2SS Control` is the operator-facing name for the standalone
  `vlc2ssgui` app.
- `Sonic Sphere` means only the physical sphere, hardware, venue, or deployment target.
- `VLC2SS renderer pack` names the in-tree renderer assets and runtime definitions.

## 1. Summary

Build a complete VLC2SS playback system around stock VLC.

VLC remains the user-facing player and media engine: it opens files, manages
playlists, demuxes, decodes, seeks, displays video, handles subtitles, and owns
ordinary playback controls. The VLC2SS signal path starts at VLC's decoded PCM
audio-output boundary. From there, a native VLC audio output module named
`vlc2ss` renders decoded PCM into Sonic Sphere speaker output and forwards
the result to a backend.

The system has four major product areas:

1. VLC `vlc2ss` audio output plugin.
2. VLC2SS renderer runtime and renderer pack.
3. Kernel creation workflow for deterministic SpatGRIS MBAP/static-matrix
   packages.
4. Standalone VLC2SS Control app for real-time operational visibility and route
   selection.

The product should let an operator use VLC as the playback frontend for Sonic
Sphere while preserving clear proof of what signal path is active, what renderer
or kernel is selected, whether output is connected, and whether decoded audio is
actually flowing through the expected channels.

## 2. Problem

Sonic Sphere needs a reliable way to play ordinary media files, multichannel
bed formats, and SpatGRIS-derived spatial renders through a 30-speaker dome plus
sub/LFE output without rebuilding a complete media player.

VLC already solves the player side: file support, playlists, codecs, transport
controls, video, subtitles, and libVLC embedding. It does not natively know how
to render arbitrary decoded input layouts into Sonic Sphere's private 30.1
speaker target, and ordinary platform audio outputs should not be forced to
pretend that Sonic Sphere's dome is a standard layout.

The system also needs an operator-facing truth surface. Command-line flags and
logs are not enough during real use. The operator must be able to see whether
VLC is actually using the VLC2SS output module, which input layout was
decoded, which renderer or kernel is active, whether the backend is real,
stubbed, or failed, and whether input/output meters are advancing.

## 3. Product Goals

1. Make stock VLC a usable playback frontend for Sonic Sphere.
2. Keep VLC2SS rendering isolated behind a VLC audio output module.
3. Render decoded VLC PCM into a deterministic Sonic Sphere output target.
4. Support bundled Orbisonic renderer definitions for common bed layouts.
5. Support deterministic SpatGRIS MBAP kernel packages for project-specific
   spatial setups.
6. Provide development backends that work without Sonic Sphere hardware.
7. Preserve a clean backend abstraction for future real hardware or transport
   output.
8. Publish local telemetry suitable for a standalone monitor app.
9. Give the operator a visible, low-noise view of plugin, renderer, backend,
   timing, warnings, and meters.
10. Keep real-time audio callbacks bounded and safe.

## 4. Non-Goals

1. Do not replace VLC's media-opening, demuxing, decoding, video, subtitle, or
   playlist systems.
2. Do not implement this as a VLC audio filter.
3. Do not teach VLC's normal CoreAudio, ALSA, WASAPI, JACK, or other platform
   audio outputs about Sonic Sphere's private 30.1 layout.
4. Do not silently fold down, reorder, or drop high-channel-count output.
5. Do not parse JSON, scan directories, open files, allocate unbounded memory,
   or communicate with UI/network services inside the audio callback.
6. Do not embed the monitor app inside VLC for v1.
7. Do not claim hardware playback success from null/file backend tests.
8. Do not copy GPL SpatGRIS implementation code into the LGPL VLC module.
9. Do not create a signed/notarized installer or public package for v1.
10. Do not require self-service installation.
11. Do not redesign the existing `vlc2ssgui` layout from scratch.
12. Do not move 31-channel meters or route-test UI into VLC itself.
13. Do not make BlackHole, Loopback, or Dante Virtual Soundcard separate backend
    abstractions. They are selectable CoreAudio devices.
14. Do not treat Monitor Output as proof of Production Output.
15. Do not route live PCM through the helper app as a requirement for audio
    playback.
16. Do not silently fall back from Production Output to Monitor Output.

## 5. Users

Primary user:

- Sonic Sphere operator using VLC to play media through a Sonic Sphere
  installation.

Secondary users:

- Developer validating renderer, plugin, backend, timing, and telemetry
  behavior.
- Installer or technician verifying that a venue machine is configured
  correctly.
- Content preparer creating deterministic VLC2SS kernels from SpatGRIS
  projects or other trusted matrix-generation workflows.

## 6. System Overview

```text
Media file / playlist / stream
  -> VLC input, demux, decode, timing, video, subtitles
  -> VLC vlc2ss audio output module
      -> decoded PCM validation and conversion
      -> VLC channel-order mapping
      -> renderer selection or kernel package loading
      -> VLC2SS render to physical output channels
      -> Production Render Output backend write
      -> optional Monitor Output downmix/backend write
      -> telemetry publication
  -> VLC2SS Control
```

There are two render-input modes:

1. Bundled renderer mode:
   decoded VLC PCM -> Orbisonic renderer JSON -> 31-channel `30.1` output.

2. Static kernel package mode:
   decoded VLC PCM -> validated `.sskernel` static matrix -> package-defined
   output channels.

For the standard Sonic Sphere target, rendered output ordering is:

```text
outputs 0..29 = dome speakers 1..30
output 30 = sub / LFE
```

## 7. Component Requirements

### 7.1 VLC `vlc2ss` Audio Output Plugin

The plugin must be implemented as a VLC audio output module with shortcut:

```sh
vlc --aout=vlc2ss path/to/media
```

Required responsibilities:

- Register as a VLC audio output module named `vlc2ss`.
- Accept decoded PCM from VLC, not compressed pass-through.
- Prefer interleaved `FL32` inside the VLC2SS path.
- Capture VLC's actual decoded sample rate, channel count, channel mask, and
  plugin-facing channel order.
- Select a bundled renderer automatically when the layout is unambiguous.
- Accept an explicit renderer override when automatic selection is insufficient.
- Accept a static kernel package override through `--vlc2ss-kernel`.
- Allocate bounded scratch buffers at stream start, not during playback.
- Process large incoming blocks in chunks no larger than
  `--vlc2ss-max-block-frames`.
- Handle start, stop, play, pause, resume, flush, drain, volume, mute, and timing
  reports explicitly.
- Reset renderer and timing state on flush/seek boundaries.
- Fail clearly for invalid layouts, renderer mismatches, missing assets, invalid
  kernels, unsupported sample formats, and unavailable backends.

Required options:

```text
--vlc2ss-renderer=auto
--vlc2ss-renderer-root=<path>
--vlc2ss-target=<path>
--vlc2ss-kernel=<path>
--vlc2ss-output=null|file|default
--vlc2ss-latency-ms=auto|<number>
--vlc2ss-debug=false
--vlc2ss-dump-input-pcm=false
--vlc2ss-dump-rendered-pcm=false
--vlc2ss-max-block-frames=8192
--vlc2ss-stereo-angle-degrees=90
```

Current implementation status:

- The plugin, option surface, bundled renderer path, static kernel path,
  timing path, null backend, and file backend exist in this checkout.
- `default` backend is reserved for real Sonic Sphere output. It fails clearly
  instead of silently falling back when the CoreAudio route is disabled,
  unproven, or cannot be opened.

### 7.2 Bundled Renderer Runtime

The bundled renderer runtime must load renderer specs from:

```text
modules/audio_output/vlc2ss/renderers
```

Renderer specs must follow the filename pattern:

```text
<renderer_id>/<renderer_id>.renderer.json
```

Required renderer families include:

```text
mono_1_0
stereo_2_0
binaural_2_0_narrow
quad_4_0
5_1
5_1_2
5_1_4
7_1
7_1_2
7_1_4
9_1_4
9_1_6
harmony_bloom_8ch
auro_8_0
auro_9_1
auro_10_1
auro_11_1_5_1_5h_t
auro_11_1_7_1_4h
auro_13_1
```

The target topology must default to:

```text
sphere-fey-30.1.json
```

Renderer loader requirements:

- Validate renderer root and target topology.
- Require 30 full-range dome outputs plus sub/LFE output index 30 for the
  standard target.
- Validate channel count, channel descriptors, kernel output count, and sparse
  kernel structure.
- Convert Orbisonic dome speaker IDs `1..30` to output indexes `0..29`.
- Treat output index `30` as sub/LFE.
- Route LFE and bass-management feeds only to the sub output.
- Reject renderer/input mismatches before playback starts.

Renderer processing requirements:

- Clear each output block before rendering.
- Apply input-major sparse gains for full-range channels.
- Preserve low-pass/bass filter state across audio blocks.
- Reset DSP state on start and flush.
- Avoid clipping or limiting unless explicitly required by a future renderer
  spec.

### 7.3 Static SpatGRIS MBAP Kernel Package Runtime

The system must support deterministic package-based render kernels for
SpatGRIS-derived setups.

Kernel packages must be directory packages for MVP:

```text
kernel.sskernel/
  manifest.yaml
  source_docs/
    spatgris_project.xml
    speaker_setup.xml
    source_positions.osc.txt
  canonical/
    source_positions.json
    speaker_setup.normalized.json
    project_slots.normalized.json
  runtime/
    matrix.f32
    matrix.json
  patches/
    output_patch_map.json
```

Package requirements:

- `manifest.yaml` is authoritative.
- Static matrix runtime mode is required for MVP.
- `runtime/matrix.f32` is little-endian float32, row-major
  `[input_source][speaker_output]`.
- `runtime/matrix.json` is the human-readable matrix companion.
- `patches/output_patch_map.json` is the source of truth for arbitrary Sonic
  Sphere output routing.
- Source docs and canonical docs must be present and hash-checked.
- Matrix byte length must match input and output counts.
- Matrix values must be finite.
- Output patch indexes must be unique and complete.
- VLC input role order in the package must match VLC internal channel order.
- `Unknown-chan-mask` and Ambisonics are rejected unless a later explicit
  manifest mode is added.

Current implementation status:

- The static package loader, validator, hash checks, VLC layout validation, and
  matrix renderer exist in this checkout.
- The runtime does not compute MBAP gains inside VLC.

### 7.4 Kernel Creation Workflow

The kernel creation workflow must turn a trusted SpatGRIS Cube/MBAP render state
into a deterministic VLC2SS package.

Operational sequence:

1. Open the intended SpatGRIS project.
2. Confirm the project is using Cube mode.
3. Confirm Cube mode maps to MBAP behavior.
4. Load the intended Sonic Sphere speaker setup.
5. Capture source positions from OSC/runtime state or another documented
   authoritative source.
6. Capture source spans, mutes, direct-outs, and relevant gains.
7. Export or copy project XML.
8. Export or copy speaker setup XML.
9. Save source-position OSC commands or a canonical equivalent.
10. Generate or extract a trusted static matrix.
11. Build canonical JSON documents.
12. Build the output patch map.
13. Pack the `.sskernel` directory.
14. Validate and inspect the package before playback.

The current helper is:

```sh
python3 modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py \
  pack-spatgris-mbap \
  --project source_docs/spatgris_project.xml \
  --speakers source_docs/speaker_setup.xml \
  --source-osc source_docs/source_positions.osc.txt \
  --canonical-source-positions canonical/source_positions.json \
  --canonical-speaker-setup canonical/speaker_setup.normalized.json \
  --canonical-project-slots canonical/project_slots.normalized.json \
  --vlc-layout '3F2R/LFE' \
  --output-patch patches/output_patch_map.json \
  --matrix-f32 runtime/matrix.f32 \
  --matrix-json runtime/matrix.json \
  --matrix-provenance spatgris-exported \
  --out build/kernels/spatgris-mbap-v1.0-3F2R-LFE.sskernel
```

The helper must also support:

```sh
python3 modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py validate <package>
python3 modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py inspect <package>
```

Important boundary:

- The packer currently requires a trusted static matrix and canonical JSON
  documents. It does not yet compute MBAP gains.
- Future work may add full SpatGRIS XML parsing, OSC canonicalization, MBAP
  gain generation, or a compatible extraction tool with reference fixtures.

### 7.5 Backends And CoreAudio Device Output

The backend abstraction must separate rendering from delivery.

Required backend modes:

- `null`: accepts rendered frames and drops them. Used for lifecycle, timing,
  and renderer validation.
- `file`: writes raw interleaved float PCM to disk. Used for inspection and
  tests.
- `default`: resolves to the configured production CoreAudio route in a site
  profile. It must fail clearly when that route cannot be opened or validated.

The plugin must never silently substitute `null` for a failed production route.

For macOS v1 site deployment, the real output backend is CoreAudio multichannel
device output. Selectable production devices may include:

- Dante Virtual Soundcard.
- Loopback.
- BlackHole 64ch or larger.
- Aggregate Device.
- Physical multichannel CoreAudio interface.

These are CoreAudio devices, not separate VLC2SS backend families.

The production route must fail before playback starts when:

- the selected device cannot expose at least 31 output channels;
- the selected channel range is invalid;
- the requested sample rate cannot be opened or proven;
- the actual device format suggests downmix, truncation, channel duplication, or
  unstable channel count;
- the configured production route is missing or disconnected.

For the standard Sonic Sphere target:

- outputs 0..29 are dome speakers 1..30;
- output 30 is sub/LFE;
- optional physical channels above 31 must be silent unless explicitly assigned
  by the route contract.

### 7.6 Active Profile

VLC2SS uses one active site profile as the source of truth for
operator-selectable route settings.

The companion app edits the active profile. The plugin reads the active profile
at startup and when a VLC-safe restart/apply path is used. VLC itself should
only show minimal status and the active profile name.

Suggested profile fields:

- renderer_id or kernel_id
- renderer_path or kernel_package_path
- renderer_mode
- production_coreaudio_device_uid
- production_coreaudio_device_name_snapshot
- production_output_channel_start
- production_output_channel_count
- monitor_coreaudio_device_uid
- monitor_coreaudio_device_name_snapshot
- monitor_output_channel_start
- monitor_output_channel_count
- monitor_downmix_policy
- sample_rate_policy
- buffer_policy
- fallback_policy
- telemetry_enabled

### 7.7 Dual Output Model

VLC2SS supports two independent output routes.

Output 1 Monitor defaults to `System Default` and remains enabled. Output 2
Sonic Sphere defaults to a CoreAudio device whose name contains `Dante Virtual
Soundcard`; if that device is absent, the route is displayed and saved as
`not set`. Output setting changes are persisted and take effect on the next
VLC output start or restart.

Production Render Output is the authoritative Sonic Sphere path. It receives the
selected renderer/kernel output and writes 31 logical channels to the selected
CoreAudio production device.

For the standard 30.1 target:

- logical channels 0..29 are Sonic Sphere dome speakers 1..30;
- logical channel 30 is sub/LFE.

Production success requires the production route to write the expected channel
count to the selected production device and pass the site route test.

Monitor Output is a separately routable stereo downmix of the current decoded
VLC stream. It is intended for headphones, booth monitors, local speakers,
Loopback, BlackHole, or other confidence-monitoring routes.

The monitor output is not production proof. Monitor-only playback must be
labeled Preview Only.

The `vlc2ss` plugin owns audio production for both routes. The companion app
selects, displays, and controls the routes through the non-realtime control
channel. The companion app must not be required for the audio callback to
complete.

Monitor Output should use a deterministic VLC2SS monitor downmix of the current
decoded VLC PCM. It must use the same resolved VLC input layout and stream order
as the production renderer.

The monitor policy is `dolby-loro-minus3db-v1`. Mono duplicates to L/R. Stereo
passes L/R through. 5.1 Lo/Ro folds C and Ls/Rs at -3 dB and excludes LFE. 7.1
first folds side and rear surrounds into the Lo/Ro surround path, then applies
the same 5.1-to-stereo fold. VLC2SS must log and expose the selected monitor
downmix policy.

Monitor downmix output:

- is stereo by default;
- can be enabled as a confidence downmix;
- is independently mutable, gainable, and routable;
- must never mutate production audio;
- must never redefine the production topology;
- must never be treated as proof of production route success.

Current implementation note: physical Monitor Output is explicitly deferred as
of Slice 8. The plugin publishes Monitor L/R preview telemetry from the
deterministic downmix and exposes monitor route state as `disabled` or
`preview-only`; it does not open a separate monitor CoreAudio stream.

Failure rules:

- If Production Output fails, production playback must fail clearly before start
  or stop with a visible error. Do not silently continue as if 30.1 output is
  active.
- If Monitor Output fails, keep Production Output running when production is
  healthy and show Monitor Output failed.
- If both routes target the same CoreAudio device, require non-overlapping
  channel ranges or an explicit route contract.
- If Production Output is muted or unavailable while Monitor Output is active,
  label the state Preview Only.
- If the production device exposes fewer than 31 channels, fail production route
  validation.
- If CoreAudio reports an actual format inconsistent with the requested
  production channel count, mark downmix/truncation risk and fail strict
  production.
- Never silently switch renderer, production device, or monitor device during
  active playback.
- When a change requires a VLC-safe output restart, show Restart Required rather
  than pretending the setting applied live.

### 7.8 Route Test

VLC2SS Control must support a route/channel test for the production output.

Minimum route-test functions:

- test production output 1;
- test production output 2;
- continue through production output 30;
- test production output 31 as sub/LFE;
- all spatial outputs, low level;
- sub/LFE only;
- monitor L/R test.

The UI must show the corresponding meters during each test. A route test
passing in the monitor path does not prove production output. A route test
passing through null or file backend does not prove physical output.
Every route-test result must expose target, expected route, channel index/range,
start/stop timestamps, result, low-level status, operator-gate status, and
physical-proof state. `stream_open` is not physical proof; `physical_proof` can
only become true after an explicitly approved route/channel walk or equivalent
site validation gate passes.

### 7.9 Telemetry Publisher

The plugin must publish local telemetry for the monitor app without violating
real-time audio constraints.

Audio callback may update only bounded, preallocated state:

- Atomic counters.
- Fixed-size meter accumulators.
- Fixed-size status fields prepared outside the callback.
- Latest block timing values.

A non-real-time publisher thread should copy latest state at display cadence,
for example 30 Hz or 60 Hz, into local shared memory.

Recommended macOS transport:

- POSIX shared memory for latest-frame payload.
- Provider registry/lease file for discovery.
- No pointers or heap-owned objects in shared memory.
- Provider heartbeat and frame/commit sequence counters.

Suggested names:

```text
~/Library/Caches/VLC2SS/Telemetry/registry-v1/providers/
/vlc2ss.vlc.1.<provider-id>
```

Discovery is not data truth. The monitor must require advancing frame/commit
sequence and coherent payload contents before showing the provider as live.

Dual-output telemetry must remain versioned and backwards-compatible.
Telemetry should distinguish:

- source input meters;
- production renderer meters;
- production physical output write meters when available;
- monitor output meters;
- sub/LFE meter;
- production route state;
- monitor route state;
- production device facts;
- monitor device facts;
- preview-only state.

Meters must not consume, mutate, or gate audio. Physical output meters may only
be labeled physical when they are attached to the actual output write path or
verified capture path.

### 7.10 VLC2SS Control

The monitor app is a standalone local app, not a VLC panel.

Recommended v1 shape:

- Native macOS SwiftUI app.
- Local-only shared-memory telemetry reader.
- Read-only for v1.
- No network dependency.
- No VLC GUI integration requirement.

The v1 monitor must show:

- Provider state: none, found/no frames, live, stale, PID gone, multiple
  providers.
- Current media identifier or short title when available.
- Sample rate.
- Decoded VLC channel layout and channel count.
- Renderer ID or kernel ID.
- Renderer source: auto, manual, or kernel package.
- Target topology or package output patch.
- Production Output device, channel range, backend name, and state.
- Monitor Output device, format, downmix policy, and state.
- Output channel count.
- Input meters up to 32 channels.
- Production rendered output meters, including sub/LFE.
- Monitor L/R meters.
- Peak/RMS or equivalent activity values.
- Stale meter indication.
- Timing health, latency, pause, drain, flush, and underrun/stall warnings.
- Recent warnings and hard failures.

V2 controls may include:

- Select renderer mode: automatically selected renderer or all-mono render path.
- Select renderer override.
- Select production output device.
- Select monitor output device.
- Run route tests.
- Select backend mode for development.
- Toggle debug logging.
- Toggle PCM dumps.
- Request audio-output restart.
- Clear visible error state.
- Copy diagnostic bundle path.

Controls must use a separate non-real-time control channel, preferably a
local-only Unix domain socket. They must not mutate renderer topology, output
channel count, or backend device identity in-place unless the backend and VLC
restart path can do so safely.

Current implementation status:

- The standalone monitor app is implemented under `extras/vlc2ss/vlc2ssgui`.
- V1 reads local telemetry, displays Main/Settings/Diagnostics, inventories the bundled renderer pack, and copies diagnostics.
- Minimal renderer-mode control is implemented over a provider-local Unix domain socket; no GUI/control code is reachable from the VLC audio callback.

## 8. Key User Flows

### 8.1 Play Through Bundled Renderer

```sh
vlc --aout=vlc2ss \
  --vlc2ss-output=null \
  --vlc2ss-renderer=auto \
  media.wav
```

Expected behavior:

- VLC opens and decodes media.
- Plugin receives decoded PCM.
- Renderer is selected from VLC layout.
- Renderer validates input count and roles.
- Output is rendered to 31-channel Sonic Sphere order.
- Null backend accepts frames.
- Timing reports keep VLC playback stable.

### 8.2 Render To File For Inspection

```sh
vlc --aout=vlc2ss \
  --vlc2ss-output=file \
  --vlc2ss-renderer=stereo_2_0 \
  media.wav
```

Expected behavior:

- Plugin writes raw interleaved float rendered output to
  `vlc2ss-rendered-f32-31ch.raw`.
- Output can be inspected without Sonic Sphere hardware.

### 8.3 Play Through Static Kernel Package

```sh
vlc media.wav \
  --aout=vlc2ss \
  --vlc2ss-output=file \
  --vlc2ss-kernel=/absolute/path/to/kernel.sskernel
```

Expected behavior:

- Plugin loads and validates package.
- Package VLC role order must match decoded VLC layout.
- Static matrix renders input frames into package-defined output channels.
- File or future real backend receives rendered output.

### 8.4 Monitor Active Playback

Expected behavior:

- Monitor discovers VLC provider.
- Monitor waits for valid frame sequence before showing live state.
- Operator sees current input layout, renderer/kernel, backend, meters, timing,
  and warnings.
- Stale or failed provider states are visually distinct from silence.

## 9. Acceptance Criteria

MVP is acceptable when:

1. VLC builds with the `vlc2ss` audio output module.
2. `vlc --aout=vlc2ss` selects the module.
3. Decoded PCM reaches the plugin and compressed pass-through is rejected.
4. Bundled renderer assets load from the in-tree renderer root.
5. Automatic renderer selection works for standard unambiguous layouts.
6. Explicit renderer mismatch fails at stream start with a clear message.
7. Renderer output ordering matches Sonic Sphere `30.1` conventions.
8. Bass/LFE feed reaches output index 30.
9. Null backend validates playback lifecycle without hardware.
10. File backend writes inspectable interleaved float output.
11. `default` backend fails clearly when no real backend is linked.
12. Pause, resume, seek/flush, drain, and stop do not leave stale renderer or
    timing state.
13. Static `.sskernel` packages can be packed, inspected, validated, loaded, and
    rendered through VLC.
14. Kernel package validation catches hash, matrix length, non-finite value,
    patch-map, and VLC role-order failures.
15. Focused automated tests cover renderer loading, renderer DSP, 5.1 channel
    mapping, package hashing, VLC layout roles, package loading, and failure
    cases.
16. Runtime smoke tests prove null and file backend behavior without claiming
    hardware playback.
17. Monitor v1 can show live plugin state from local telemetry without touching
    the audio callback.
18. PRD explicitly states expert-only one-off deployment and no signed package
    requirement.
19. VLC2SS builds against the intended VLC 3.0.23-compatible target or the
    documented stable replacement.
20. The selected production CoreAudio device exposes at least 31 output
    channels.
21. Production route fails clearly when channel count, sample rate, or device
    identity cannot be proven.
22. Production Output and Monitor Output are displayed as separate routes.
23. Monitor Output can be routed independently from Production Output.
24. Monitor-only playback is labeled Preview Only.
25. Renderer selection is controlled by VLC2SS Control or an active profile,
    not duplicated in multiple places.
26. Production output device selection is controlled by VLC2SS Control or an
    active profile.
27. Monitor output device selection is controlled by VLC2SS Control or an
    active profile.
28. Route test can walk production outputs 1 through 31 and monitor L/R.
29. Null/file backend tests remain explicitly non-hardware proof.

## 10. Milestones

### Milestone 1: Plugin And Bundled Renderer MVP

- In-tree VLC module registration.
- Option parsing.
- Renderer loader.
- Renderer runtime.
- Channel-map validation.
- Null and file backends.
- Timing/lifecycle callbacks.
- Focused tests and runtime smoke plan.

### Milestone 2: Static Kernel Package MVP

- Package manifest and file shape.
- Packer, validator, and inspector.
- Hashing and deterministic ID rules.
- VLC layout role validation.
- Static matrix renderer in plugin.
- Package fixture tests.

### Milestone 3: Telemetry Publisher

- Callback-safe meter/status state.
- Non-real-time publisher thread.
- Shared-memory frame format.
- Provider registry and heartbeat.
- Tests for stale/dead provider detection.

### Milestone 4: Monitor App V1

- Native macOS read-only app.
- Provider discovery.
- Signal-path summary.
- Input/output meters.
- Backend and timing health.
- Warning/error surface.

### Milestone 5: CoreAudio Backend And Expert Deployment

- CoreAudio production output backend.
- Production device selection by UID/name.
- Required channel-count validation.
- Requested-vs-actual device format diagnostics.
- Production route failure on invalid devices.
- Expert deployment instructions for VLC 3.0.23-compatible builds.

### Milestone 6: Dual Output And Site Qualification

- Production Render Output route.
- Monitor Output route.
- Independent CoreAudio device selection for both routes.
- Monitor downmix policy.
- Route/channel test UI.
- Site-specific Sonic Sphere/Dante acceptance.

## 11. Risks And Open Questions

- The current implementation history includes a deprecated VLC 4.x development
  checkout, while the expert deployment baseline is stable desktop VLC 3.0.23
  as of 2026-06-10. A
  compatibility port/build against the stable branch is required before site
  deployment instructions can target a normal VLC release.
- Real CoreAudio production output is not linked in this tree.
- Static SpatGRIS matrix generation still depends on a trusted external export
  or extraction path.
- Full MBAP gain generation inside this repo is future work and must respect
  SpatGRIS licensing boundaries.
- VLC channel order must remain treated as plugin-facing truth, not container
  channel order.
- Hardware-output success requires physical or site-specific proof; null/file
  tests are not enough.
- Monitor telemetry schema must be versioned before app and plugin ship as
  separate components.

## 12. Documentation Requirements

Keep these documents aligned:

- Top-level PRD: overall product requirements and milestone boundaries.
- `modules/audio_output/vlc2ss/README.md`: current build, run, options,
  test, and known limitations.
- `modules/audio_output/vlc2ss/SPATGRIS_MBAP_KERNEL.md`: implemented kernel
  package behavior and operator commands.
- `vlc2ss_vlc_aout_codex_work_package.md`: historical plugin work package
  and detailed implementation guidance.
- `vlc2ss_spatgris_mbap_kernel_codex_spec.md`: detailed kernel package
  and future MBAP generation specification.
- `vlc2ss_monitor_app_prd.md`: monitor-specific app requirements.
- `vlc2ssgui_codex_work_package.md`: implementation package for the standalone
  monitor app.

## 13. Current Checkout Snapshot

As of this PRD:

- The repo-local implementation proof is in a deprecated VLC 4.0.0-dev source
  tree.
- Expert deployment work is now scoped to the current stable desktop VLC release
  baseline, VLC 3.0.23 as of 2026-06-08.
- VLC plugin code exists.
- Bundled renderer runtime exists.
- Orbisonic renderer assets are vendored.
- Null and file development backends exist.
- Static kernel package loader and helper tool exist.
- Telemetry publisher, reader, schema v6, and `vlc2ss-telemetry-dump` exist.
- Standalone `vlc2ssgui` exists under `extras/vlc2ss/vlc2ssgui`.
- Local renderer-mode control exists through a provider-local Unix socket.
- Read-only CoreAudio route probes report device identity, output channel
  capacity, stream-buffer facts, nominal sample-rate agreement, and active
  profile range readiness without opening or writing an output stream.
- CoreAudio backend planning and guarded stream start are fail-closed and
  test-covered: ready probes are blocked as `coreaudio_output_disabled` until
  the explicit output gate is set. With the gate set, the backend builds the
  writer contract and interleaved FL32 CoreAudio adapter description, rechecks
  the selected device UID, nominal sample rate, and output stream channel
  capacity immediately before start, and can create/start an IOProc. The IOProc
  drains rendered frames from the owned circular producer/callback handoff ring,
  writes only the selected production channel range, zero-fills unmanaged
  channels and underrun frames, and keeps callback reads bounded by
  `--vlc2ss-max-block-frames`. Backend diagnostics and telemetry schema v6
  expose handoff readiness, capacity/available frames, write/read counts,
  callback count, accepted/rejected frames, overrun/underrun frame totals,
  selected CoreAudio UID, profile name snapshot, actual device name, device
  channel capacity, configured output range, nominal sample rate, and format
  facts.
  The provider-local control socket also exposes a read-only
  `backend_diagnostics` command; GUI diagnostics bundles include the telemetry
  fields, while the visible Diagnostics tab no longer exposes a Backend
  Diagnostics tray.
- `extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh` passes locally,
  covering Swift tests, app bundle creation, file-backend output,
  `equal_mono_31` telemetry, renderer-control auto-stereo behavior, and 5.1
  renderer/mismatch behavior.
- Real CoreAudio stream open/start and callback handoff writes are guarded
  behind explicit opt-in. Route-test replies now expose a low-level,
  operator-gated route-walk proof envelope, but physical site route proof is not
  implemented and remains human-gated.
- Physical Monitor Output is explicitly deferred; Monitor L/R remains
  preview-only telemetry and route-test state, not a separate output backend.
- Real Sonic Sphere hardware, Dante Virtual Soundcard, and site output remain
  unvalidated by local null/file backend smokes.
