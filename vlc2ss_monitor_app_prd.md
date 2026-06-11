# Product Requirements Document: vlc2ssgui for VLC

Status: v0.1 locally validated PRD
Date: 2026-06-08
Related work:

- `vlc2ss_vlc_aout_codex_work_package.md`
- `vlc2ss_spatgris_mbap_kernel_codex_spec.md`
- `vlc2ssgui_codex_work_package.md`
- VLC `vlc2ss` audio output module

## Terminology

- `vlc2ssgui` names the standalone GUI/monitor app.
- `VLC2SS Control` is the operator-facing name for the standalone
  `vlc2ssgui` app.
- `VLC2SS` names the VLC audio-output software being monitored.
- `vlc2ss` is the CLI/module/schema/path prefix.
- `Sonic Sphere` means only the physical sphere, hardware, venue, or deployment target.

## 1. Summary

Build a standalone VLC2SS Control monitor/control app that shows what the VLC
`vlc2ss` audio output module is doing in real time.

The app is not a panel embedded inside VLC. VLC remains the player frontend:
opening files, managing playlists, demuxing, decoding, seeking, video, subtitles,
and playback controls. VLC2SS Control is a separate local app that
connects to the `vlc2ss` audio output module and displays decoded-input
state, renderer state, production output state, monitor output state, backend
facts, timing, meters, warnings, and safe control actions.

The main product goal is operational clarity. A user should not need to infer
what VLC is doing from command-line flags or logs. The monitor should make the
current signal path visible at a glance.

## 1.1 Current Validation

As of 2026-06-08, the v0.1 local implementation is present under
`extras/vlc2ss/vlc2ssgui` and the full headless checklist passes:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
```

That checklist validates Swift tests, app bundle creation, file-backend render
output, `equal_mono_31` live telemetry, renderer-mode control over the local
Unix socket, and 5.1 renderer/mismatch behavior. This remains a local
null/file-backend validation; physical Sonic Sphere hardware output is still a
separate site gate.

## 1.2 Approved UI Direction

The existing `vlc2ssgui` Main / Settings / Diagnostics layout is the approved
product direction. Future work must extend this layout, not replace it.

The app should remain dense, operational, and low-noise. Do not turn it into a
marketing surface, landing page, or wizard-only app.

Approved structure:

- Main: live signal path, status, input meters, production output meters,
  sub/LFE meter, monitor output meters, urgent warnings.
- Settings: renderer selection, production output device selection, monitor
  output device selection, active profile, route-test controls.
- Diagnostics: provider state, telemetry state, backend facts, device facts,
  error counters, logs, copy diagnostics.

## 2. Problem

The VLC audio output plugin is intentionally headless. It can be selected with
`--aout=vlc2ss`, and it can log renderer/backend decisions, but that is not
enough for a human operator working with Sonic Sphere.

Without a GUI, the user cannot easily answer:

- Is VLC actually using the VLC2SS output module?
- What input layout did VLC decode?
- Which VLC2SS renderer did the module choose?
- Is the backend connected, stubbed, or failed?
- Are the input and 31 rendered output channels active?
- Is LFE/sub routing active?
- Which CoreAudio device is selected for Production Output?
- Is Monitor Output active, muted, failed, or preview-only?
- Is playback draining, paused, flushed, or stalled?
- Did a renderer mismatch happen?
- Is telemetry alive only at the discovery layer, or are real frames publishing?

This creates confusion even when the plugin technically works.

## 3. Goals

1. Provide a separate macOS GUI that visibly confirms VLC/VLC2SS state.
2. Show live decoded input layout and selected renderer.
3. Show live input and output activity meters.
4. Show backend state and timing health.
5. Show clear errors and warnings without requiring log inspection.
6. Show Production Output and Monitor Output as separate routes.
7. Keep Monitor Output independently routable while making clear that it is not
   production proof.
8. Keep the VLC audio callback safe: no UI, network, file, JSON, blocking locks,
   or unbounded allocation in the real-time audio path.
9. Use a local low-latency data channel suitable for display-rate telemetry.
10. Make the first version useful as a read-only monitor before adding controls.
11. Preserve a clean path to future controls without baking control behavior into
   the audio callback.

## 4. Non-Goals

1. Do not embed a custom vlc2ssgui panel inside VLC for v1.
2. Do not make VLC's platform audio outputs understand 30.1.
3. Do not stream hot telemetry over UDP, HTTP, WebSockets, Dante, or any network
   protocol for the primary local UI path.
4. Do not make the audio callback directly communicate with the GUI.
5. Do not require VLC to run with a visible custom interface.
6. Do not implement hardware backend controls until the monitor can prove the
   existing null/file/backend state accurately.
7. Do not create a signed/notarized installer or public package for v1.
8. Do not require self-service installation.
9. Do not redesign the existing `vlc2ssgui` layout from scratch.
10. Do not move 31-channel meters or route-test UI into VLC itself.
11. Do not make BlackHole, Loopback, or Dante Virtual Soundcard separate backend
    abstractions. They are selectable CoreAudio devices.
12. Do not treat Monitor Output as proof of Production Output.
13. Do not route live PCM through the helper app as a requirement for audio
    playback.
14. Do not silently fall back from Production Output to Monitor Output.

## 5. Users

Primary user:

- Sonic Sphere operator who wants to use VLC as a playback frontend and needs a
  visible operational view of routing, renderer choice, backend state, and signal
  activity.

Secondary users:

- Developer validating the VLC `vlc2ss` plugin.
- Installer or technician checking whether Sonic Sphere playback is actually
  connected.
- Future on-site operator who needs a low-noise dashboard while VLC handles media.

## 6. Product Shape

The product has two components:

1. VLC telemetry publisher inside the `vlc2ss` audio output module.
2. Standalone VLC2SS Control app.

Recommended v1 app technology:

- Native macOS SwiftUI app.
- Local-only shared-memory telemetry reader.
- No network dependency.
- No VLC GUI integration.

The companion app controls and displays both output routes. The VLC plugin owns
realtime audio rendering, output, and telemetry. The helper app must not become
the realtime audio engine.

The app can later be ported or wrapped for other platforms, but the first slice
should prioritize the current macOS development and Sonic Sphere deployment path.

## 7. Architecture

### 7.1 High-Level Flow

```text
VLC media playback
  -> demux/decoder
  -> vlc2ss audio output module
  -> render to 30.1
  -> backend

vlc2ss audio output module
  -> callback-safe latest state and meter accumulators
  -> non-real-time telemetry publisher thread
  -> POSIX shared-memory latest-frame segment
  -> provider registry/lease file
  -> vlc2ssgui
```

### 7.2 Realtime Boundary

The audio callback may update only preallocated, bounded state:

- Atomic counters.
- Fixed-size meter arrays.
- Fixed-size status fields prepared outside the callback.
- Latest block timing values.

The audio callback must not:

- Allocate memory.
- Parse JSON.
- Open files.
- Scan directories.
- Use network APIs.
- Block on GUI or control messages.
- Wait on a mutex that can be held by the monitor app.

### 7.3 Telemetry Publisher Thread

The `vlc2ss` module should own a non-realtime publisher thread that wakes at
display cadence, for example 30 Hz or 60 Hz. It copies the latest audio-thread
state into a shared-memory frame.

The publisher should:

- Publish a provider lease/registry entry.
- Update a heartbeat even when no media is playing.
- Update frame sequence and commit sequence only when a coherent frame is
  available.
- Publish the current writer PID and provider instance ID.
- Clear or mark the provider unavailable on shutdown.

The monitor must treat discovery as separate from data truth. A provider lease
alone is not enough; a valid frame requires advancing frame/commit sequence and
coherent payload contents.

### 7.4 Shared-Memory Transport

Use POSIX shared memory on macOS:

- `shm_open`
- `ftruncate`
- `mmap`
- fixed-size header
- fixed-size latest-frame payload
- no heap objects in shared memory
- no pointers in shared memory

Suggested naming:

- Registry directory:
  `~/Library/Caches/VLC2SS/Telemetry/registry-v1/providers/`
- Shared-memory prefix:
  `/vlc2ss.vlc.1.<provider-id>`

Exact names can change during implementation, but the design must remain local,
inspectable, and deterministic.

### 7.5 Control Channel

Controls are not required for v1. When controls are added, they should use a
separate non-realtime control channel, not the shared-memory meter frame.

Recommended v2 control transport:

- Unix domain socket, local-only.
- Small request/response command protocol.
- Non-audio thread receives and validates commands.
- Audio output restart requested through VLC-safe paths where needed.

Controls that may be practical in v2:

- Select renderer mode: automatically selected renderer or all-mono render path.
- Select renderer override.
- Select production output device.
- Select monitor output device.
- Select backend: `null`, `file`, configured production CoreAudio route.
- Run route tests.
- Toggle debug logging.
- Toggle PCM dumps.
- Request audio output restart.
- Clear visible error state.
- Copy diagnostic bundle path.

Controls that should not be live-mutated without restart:

- Renderer topology.
- Output channel count.
- Backend device identity when backend cannot hot-switch safely.
- Any setting that changes allocated buffer sizes.

## 8. Monitor And Control Requirements

### 8.1 Connection State

The app must show:

- No VLC provider found.
- Provider found but no valid frames yet.
- Provider publishing valid frames.
- Provider stale.
- Provider PID no longer alive.
- Multiple providers detected, with a selected active provider.

### 8.2 Current Signal Path

The app must show:

- Input media identifier or short media title when available.
- Sample rate.
- VLC decoded channel layout name.
- VLC decoded channel count.
- Renderer ID.
- Renderer source: `auto` or manual override.
- Target topology, defaulting to `sphere-fey-30.1.json`.
- Production output device.
- Production channel range.
- Production state: inactive, starting, active, failed, preview-only, or muted.
- Monitor output device.
- Monitor format, normally stereo.
- Monitor downmix policy.
- Monitor state: disabled, active, failed, muted, or preview-only.
- Backend name and device facts.
- Backend state: unavailable, starting, running, paused, draining, stopped,
  failed.
- Production output channel count, expected to be 31 for `30.1`.
- Main-tab renderer mode choice:
  - automatically selected renderer
  - all-mono render path

The renderer mode choice is visible on the Main tab. In read-only builds, or
when the control channel is unavailable, it must be disabled and clearly show
the current mode. When enabled, changing it must use the separate non-realtime
control channel and a VLC-safe output restart path where required.

The UI must not label Monitor Output as Sonic Sphere output. The UI must not
treat monitor meters as proof of production output.

### 8.3 Meters

The app must show:

- Input channel meters, up to 32 channels.
- Production rendered output meters, 31 channels.
- Separate sub/LFE meter.
- Monitor L/R meters.
- Peak and RMS or equivalent activity values.
- Clipping or over indicator if available.
- Stale meter indication when frame sequence stops advancing.

Meter labeling should use roles when known:

- Input: `L`, `R`, `C`, `LFE`, `rear-left`, `rear-right`,
  `middle-left`, `middle-right`, etc.
- Output: Sonic Sphere speaker/patch labels from the target topology when
  available.

### 8.4 Timing and Transport Health

The app must show:

- Audio timestamp or media time where available.
- Published latency estimate.
- Last frame age.
- Publisher heartbeat age.
- Frame sequence.
- Commit sequence.
- Drop/skip counter if the publisher misses display deadlines.
- Drain state.
- Pause state.
- Flush counter.

### 8.5 Errors and Warnings

The app must surface, at minimum:

- Default backend unavailable.
- Renderer mismatch: expected N channels, decoded M channels.
- Unsupported or ambiguous VLC layout.
- Missing renderer JSON.
- Missing or invalid target topology.
- Backend write failure.
- Production Output failed.
- Monitor Output failed.
- Preview Only state.
- Production device exposes fewer than 31 channels.
- CoreAudio actual format differs from requested production channel count.
- Restart Required after a non-live-safe route change.
- Render failure.
- Scratch allocation failure.
- Telemetry stale.
- Provider lease alive but no valid frames.

Errors should be visible as an operator-facing strip or list, not hidden in a log
view.

Failure rules:

- If Production Output fails, production playback must fail clearly before start
  or stop with a visible error.
- If Monitor Output fails, keep Production Output running when production is
  healthy and show Monitor Output failed.
- If both routes target the same CoreAudio device, require non-overlapping
  channel ranges or an explicit route contract.
- If Production Output is muted or unavailable while Monitor Output is active,
  label the state Preview Only.
- Never silently switch renderer, production device, or monitor device during
  active playback.
- When a change requires a VLC-safe output restart, show Restart Required rather
  than pretending the setting applied live.

### 8.6 Diagnostics

The app must provide a compact diagnostics area with:

- VLC PID.
- Module version or build commit when available.
- Provider instance ID.
- Shared-memory segment name.
- Registry file path.
- Last update time.
- production_device_uid.
- production_device_name.
- production_requested_channels.
- production_actual_channels.
- production_channel_range.
- production_sample_rate.
- production_backend_state.
- production_downmix_or_truncation_risk.
- monitor_device_uid.
- monitor_device_name.
- monitor_format.
- monitor_downmix_policy.
- monitor_backend_state.
- monitor_enabled.
- preview_only_state.
- Copy diagnostics button.

### 8.7 Settings Ownership

- Renderer selection lives in VLC2SS Control.
- Production output device selection lives in VLC2SS Control.
- Monitor output device selection lives in VLC2SS Control.
- Route tests live in VLC2SS Control.
- VLC preferences should not duplicate these settings beyond showing the active
  profile and opening VLC2SS Control.

Monitor controls:

- Enable/disable monitor output.
- Select monitor output device.
- Show monitor L/R meters.
- Mute monitor output.
- Show monitor downmix policy.
- Show Preview Only when production is not active.

### 8.8 Route Test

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

## 9. Suggested UI Layout

First screen should be the operational dashboard, not a landing page.

Recommended app structure:

- Top tab bar:
  - Main
  - Settings
  - Diagnostics

### 9.1 Main Tab

The Main tab is the default screen. It contains the operating surface needed
during playback:

- Production route strip:
  - Input: 5.1, 48 kHz
  - Renderer: Sonic Sphere 30.1
  - Output: Dante Virtual Soundcard, channels 1-31
  - State: Active
- Monitor route strip:
  - Downmix: Stereo monitor
  - Output: MacBook Speakers
  - State: Active

- Status strip:
  - VLC connection
  - renderer
  - backend
  - sample rate
  - input layout
  - frame age
- Renderer mode control:
  - automatic renderer
  - all-mono render path
- Transport state:
  - playing, paused, draining, flushed, stopped, or stalled
  - backend state
  - warning/error count
- Main area:
  - input meter bank
  - production 30-speaker dome/output meter map
  - sub/LFE meter
  - monitor L/R meter
  - warning/error strip
- Right inspector:
  - current renderer details
  - topology details
  - timing details
  - latest errors

### 9.2 Settings Tab

The Settings tab contains lower-frequency configuration and inspection surfaces:

- Active profile.
- Renderer selection.
- Production Output Device.
- Production channel range.
- Monitor Output Device.
- Monitor enable/mute/gain.
- Route Test.
- Apply / Restart Required state.
- Installed renderer list:
  - renderer ID
  - input layout/channel count
  - target topology
  - source path or packaged location
  - validation state when available

### 9.3 Diagnostics Tab

The Diagnostics tab contains all status and inspection details not assigned to
Main or Settings:

- Provider selector.
- VLC PID.
- Module version or build commit when available.
- Provider instance ID.
- Shared-memory segment name.
- Registry file path.
- Last update time.
- Publisher heartbeat age.
- Frame sequence.
- Commit sequence.
- Flush, drain, render error, and backend error counters.
- Production device UID and name.
- Production requested channels and actual channels.
- Production channel range and sample rate.
- Production backend state.
- Production downmix/truncation risk.
- Monitor device UID and name.
- Monitor format and downmix policy.
- Monitor backend state and enabled state.
- Preview Only state.
- Full warning/error list.
- Compact provider/shared-memory/build facts.
- Copy diagnostics button.

The UI should be dense and operational. Avoid marketing copy, oversized hero
sections, decorative cards, or explanatory filler.

## 10. Telemetry Data Model

### 10.1 Header Fields

Suggested shared-memory header:

```c
typedef struct {
    uint32_t magic;
    uint16_t schema_version;
    uint16_t header_bytes;
    uint32_t frame_bytes;
    uint32_t writer_pid;
    uint64_t provider_instance_id_hi;
    uint64_t provider_instance_id_lo;
    uint64_t provider_start_ticks;
    uint64_t heartbeat_seq;
    uint64_t frame_seq;
    uint64_t commit_seq;
    uint64_t last_publish_ticks;
} vlc2ss_telemetry_header_t;
```

### 10.2 Frame Fields

Suggested frame payload:

```c
#define VLC2SS_TELEM_MAX_INPUT_CHANNELS 32
#define VLC2SS_TELEM_OUTPUT_CHANNELS 31
#define VLC2SS_TELEM_STRING_SHORT 64
#define VLC2SS_TELEM_STRING_LONG 256

typedef struct {
    uint64_t frame_seq;
    uint64_t audio_block_seq;
    uint64_t media_time_ticks;
    uint64_t audio_time_ticks;
    uint64_t flags;

    uint32_t sample_rate;
    uint32_t input_channel_count;
    uint32_t output_channel_count;
    uint32_t backend_state;
    uint32_t renderer_source;

    char media_title[VLC2SS_TELEM_STRING_LONG];
    char input_layout[VLC2SS_TELEM_STRING_SHORT];
    char renderer_id[VLC2SS_TELEM_STRING_SHORT];
    char target_id[VLC2SS_TELEM_STRING_SHORT];
    char backend_name[VLC2SS_TELEM_STRING_SHORT];
    char last_error[VLC2SS_TELEM_STRING_LONG];

    float input_peak[VLC2SS_TELEM_MAX_INPUT_CHANNELS];
    float input_rms[VLC2SS_TELEM_MAX_INPUT_CHANNELS];
    float output_peak[VLC2SS_TELEM_OUTPUT_CHANNELS];
    float output_rms[VLC2SS_TELEM_OUTPUT_CHANNELS];

    uint64_t pause_count;
    uint64_t flush_count;
    uint64_t drain_count;
    uint64_t render_error_count;
    uint64_t backend_error_count;
} vlc2ss_telemetry_frame_t;
```

The final implementation should tune exact names and field sizes, but it must
remain fixed-size and ABI-versioned.

Dual-output telemetry must remain versioned and backwards-compatible. Telemetry
should distinguish:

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

### 10.3 Coherence Rule

The writer must publish frames with a clear coherence rule:

1. Write frame payload.
2. Publish frame sequence.
3. Publish commit sequence last.

The reader should accept a frame only if sequence and commit values indicate a
complete coherent snapshot. The UI should show stale or invalid state otherwise.

## 11. Acceptance Criteria

### 11.1 VLC Publisher

- VLC `vlc2ss` module builds with telemetry enabled.
- Publisher starts when the audio output module opens.
- Publisher shuts down cleanly when the module closes.
- Audio callback performs no unbounded allocation, file I/O, JSON parsing,
  network I/O, or GUI communication.
- Shared-memory segment is visible while VLC is running.
- Registry/lease record points to the current provider.
- Frame and commit sequences advance during playback.
- Heartbeat advances when VLC is alive but no frame is available.
- Provider goes stale when VLC exits.

### 11.2 Monitor App

- App launches without VLC running and shows "No VLC provider found."
- App detects a running VLC `vlc2ss` provider.
- App distinguishes provider lease from valid frame data.
- App shows decoded stereo input and selected `stereo_2_0` renderer.
- App shows decoded 5.1 input and selected `5_1` renderer.
- App shows `null` backend as connected/development backend.
- App shows `file` backend as active and records rendered output activity.
- App shows default backend unavailable as a clear error.
- App shows forced renderer mismatch as a clear error.
- App meters update during playback and become stale when playback stops or the
  provider stops publishing.
- Existing Main / Settings / Diagnostics layout remains recognizable.
- Main tab shows Production and Monitor route strips.
- Main tab shows input meters, production meters, sub/LFE meter, and monitor L/R
  meters.
- Settings tab exposes renderer selection, production output device selection,
  monitor output device selection, and route-test controls.
- Diagnostics tab exposes dual-output device and route facts.
- Errors are visible without opening logs.
- Preview Only state is visually distinct from Production Active.

### 11.3 Runtime Smokes

Use the existing VLC smoke pattern:

```sh
VLC_PLUGIN_PATH=/path/to/build/modules \
build/bin/vlc-static \
  --no-plugins-cache \
  --no-media-library \
  --no-auto-preparse \
  --intf=dummy \
  --play-and-exit \
  --aout=vlc2ss \
  --vlc2ss-output=null \
  /path/to/stereo.wav
```

The monitor must show:

- provider connected
- valid frames
- stereo input
- `stereo_2_0` renderer
- 31 output channels
- no stale warning while playback is active

Repeat with a 5.1 WAV and confirm:

- input layout `3F2R/LFE` or equivalent VLC layout string
- `5_1` renderer
- sub/LFE activity if present in source

## 12. Implementation Plan

### Slice 1: Telemetry Contract

- Add a small telemetry schema header.
- Add unit tests for struct sizes, version, and coherence behavior.
- Add a diagnostic reader CLI that can print the latest frame.

Deliverable:

- `vlc2ss-telemetry-dump` or equivalent local CLI.

### Slice 2: VLC Publisher

- Add bounded meter/state accumulators to the `vlc2ss` module.
- Add non-realtime publisher thread.
- Add POSIX shared-memory segment creation.
- Add provider registry/lease file.
- Add clean shutdown/stale behavior.

Deliverable:

- VLC playback publishes inspectable shared-memory state.

### Slice 3: Read-Only Monitor App

- Create SwiftUI app.
- Implement provider discovery.
- Implement shared-memory reader.
- Build operational dashboard.
- Show connection, renderer, layout, backend, meters, timing, and errors.

Deliverable:

- User can run VLC and see VLC2SS activity live.

### Slice 4: Diagnostics and Packaging

- Add copy diagnostics.
- Add app launcher script.
- Add README/runbook.
- Add smoke test checklist.

Deliverable:

- Repeatable local workflow for launching VLC and the monitor.

### Slice 5: Safe Controls

- Add local Unix-domain control socket.
- Add renderer/backend/debug command model.
- Add restart-output request path.
- Add UI controls behind explicit operator actions.

Deliverable:

- Monitor can safely request configuration changes without touching the audio
  callback directly.

## 13. Open Questions

1. Should the monitor live inside this VLC checkout under `extras/vlc2ss/`,
   or as a sibling standalone app repository?
2. Should the first monitor app be macOS-only SwiftUI, or should the UI be a
   cross-platform framework from the beginning?
3. What exact provider registry path should be canonical?
4. Should media title/metadata be published by the VLC plugin, or should v1 only
   publish file/input identity?
5. Should meter values be raw instant block peaks, display-smoothed peaks, or
   both?
6. What operator controls are safe enough for v2 without surprising VLC restart
   behavior?

## 14. Recommended Decisions

1. Build v1 as a read-only macOS SwiftUI monitor app.
2. Use POSIX shared memory for the hot display path.
3. Use provider registry/lease files only for discovery, not proof of live data.
4. Treat advancing commit sequence as the proof of valid data-plane frames.
5. Keep network mirroring out of v1.
6. Add controls only after the read-only monitor has proven the live data path.
