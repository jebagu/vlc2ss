# Codex Work Package: VLC2SS Physical Monitor Downmix And CoreAudio Monitor Output

Date: 2026-06-11
Owner: Codex
Status: implementation and automated regression gates complete; human physical monitor verification pending
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## 0. Purpose

Finish the missing audible Monitor Output path in VLC2SS without weakening the
real-time audio architecture.

The current system already computes Monitor L/R levels and shows them in
`vlc2ssgui`, but that path stops at telemetry. It does not open a separate
CoreAudio stream to the selected monitor speakers. This package turns the
existing monitor downmix into a real, independently routed stereo confidence
output while keeping Production Render Output separate from Monitor Output.

The work must also correct and lock the stereo downmix policy to the supplied
Dolby/ITU Lo/Ro guidance:

- Physical speaker monitoring uses Lo/Ro stereo, not Lt/Rt matrix surround.
- Center is mixed to left and right at -3 dB, coefficient `0.7071`.
- Surrounds are mixed in phase to the matching side at -3 dB.
- LFE is excluded from the stereo monitor downmix.
- 7.1-style side/rear surrounds must be treated explicitly and tested.

## 1. Source Documents

Read these before coding:

- `AGENTS.md`
- `vlc2ss_vlc_system_prd.md`
- `vlc2ss_monitor_app_prd.md`
- `vlc2ss_stabilization_bugfix_monitor_audio_codex_work_package.md`
- `vlc2ss_coreaudio_production_deployment_codex_work_package.md`
- `modules/audio_output/vlc2ss/README.md`
- `web/VLC2SSFlowchart/index.html`
- `web/VLC2SSFlowchart/app.js`
- `/Users/jeremyguillory/Documents/vibecode-projects/All-projects-assets/references-books-publications-standards/dolby_downmix_official_guidelines.md`
- `/Users/jeremyguillory/Documents/vibecode-projects/All-projects-assets/realtime-audio-family-standards/real_time_audio_architecture_master_standard.md`

Use the current source tree as implementation truth after reading those
documents. If docs and code disagree, verify runtime behavior before updating
either one.

## 2. Current Runtime Diagnosis

Live checks on 2026-06-11 showed this active provider state:

```text
provider_id=vlc2ss-72502-4
backend_name=coreaudio
input_layout_name=3F2M/LFE
sample_rate=48000
input_channel_count=6
output_channel_count=31
production_route_state=active
production_device_name=Orbisonic Aux Cable
production_channel_start=0
production_channel_count=31
monitor_route_state=preview-only
monitor_device_name=Studio Display Speakers
monitor_channel_start=0
monitor_channel_count=2
monitor_downmix_policy=dolby-loro-minus3db-v1
backend_stream_open=1
backend_selected_device_uid=audio.orbisonic.auxcable.device
backend_accepted_frames increasing
backend_physical_proof=0
monitor_levels nonzero
```

Live control socket probes showed:

```text
probe_monitor_route:
  probe_route=monitor
  probe_state=ready
  probe_ready=1
  probe_device_name=Studio_Display_Speakers
  probe_output_channels=8
  probe_nominal_sample_rate=48000.00
  probe_sample_rate_match=1
  probe_start=0
  probe_count=2
  physical_proof=0

route_test monitor_lr:
  route_test_state=validation_only
  route_test_result=not_run
  route_test_operator_gate_required=1
  route_test_operator_approved=0
  message=monitor_preview_only_no_physical_backend
  physical_proof=0
```

Interpretation:

- VLC decode is working.
- `vlc2ss_monitor_downmix_stereo_f32()` is producing Monitor L/R samples.
- Monitor L/R meters are real telemetry.
- The selected monitor CoreAudio device is present and capable.
- The actual audible monitor write path is not built.
- Production CoreAudio output is writing to `Orbisonic Aux Cable`, not the
  monitor speakers.

## 3. Flowchart Truth

The current flowchart shows the actual monitor path:

```text
Decoded PCM boundary
  -> Stereo monitor downmix
  -> Input, output, monitor levels
  -> Non-realtime telemetry
  -> Shared memory and registry
  -> vlc2ssgui app / CLI
```

The only path from `Stereo monitor downmix` toward speakers is:

```text
Stereo monitor downmix -> Physical monitor route
```

That edge is marked planned/not built. This work package implements that
missing edge.

## 4. Non-Negotiable Boundaries

- Do not delete, reset, or discard dirty worktree changes unless the user
  explicitly approves the exact path and action.
- Do not patch `/Applications/VLC.app` as part of this package.
- Do not change the user's system output device.
- Do not silently redirect Production Render Output to Monitor Output.
- Do not treat Monitor Output as Production Output proof.
- Do not claim Sonic Sphere, Dante, or production-room proof from monitor
  speakers.
- Do not use Monitor Output to hide a failed Production Output route.
- Do not open a real monitor CoreAudio stream without an explicit operator gate
  naming the target device, channel start, channel count, and safe level.
- Do not put CoreAudio device probing, route queries, stream open/close, JSON
  parsing, GUI control, logging, allocation, locks, blocking waits, or file I/O
  in `Play()` or any callback-reachable code.
- Do not implement Lt/Rt matrix monitoring in this package. Physical monitor
  speakers get Lo/Ro only unless a future package explicitly adds a separate
  matrix-monitor mode.

## 5. Definitions

- `Production Render Output`: the 31-channel 30.1 render intended for Sonic
  Sphere routing. Current live target: `Orbisonic Aux Cable`.
- `Monitor Downmix`: the stereo Lo/Ro confidence signal computed from decoded
  VLC PCM.
- `Physical Monitor Output`: a separate 2-channel CoreAudio stream to the
  monitor device/range in the active profile.
- `Monitor Proof`: evidence that the physical monitor stream opened, received
  frames, and produced an operator-approved audible route test.
- `Physical Proof`: reserved for an actual route test or equivalent external
  validation. Stream-open, probe-ready, and meter activity are not physical
  proof by themselves.

## 6. Dolby/ITU Downmix Contract

### 6.1 Selected Policy

Use the existing policy name:

```text
dolby-loro-minus3db-v1
```

This is a Lo/Ro stereo confidence monitor policy. It is designed for ordinary
stereo speakers and headphones. It is not matrix surround.

### 6.2 Coefficients

For mono input:

```text
Lo = M
Ro = M
```

For stereo input:

```text
Lo = L
Ro = R
```

For 3/2 or 5.1-style input:

```text
Lo = L + 0.7071*C + 0.7071*Ls
Ro = R + 0.7071*C + 0.7071*Rs
```

LFE is excluded:

```text
LFE contribution = 0
```

For 7.1-style input, first define the effective 5.1 surround feeds, then apply
the same Lo/Ro formula:

```text
Ls_effective = Lss + Lrs
Rs_effective = Rss + Rrs
Lo = L + 0.7071*C + 0.7071*Ls_effective
Ro = R + 0.7071*C + 0.7071*Rs_effective
```

Do not add a 90-degree phase filter. Do not use opposite-polarity Lt/Rt
surround terms. Those belong to matrix-surround compatibility paths, not this
speaker-monitor path.

### 6.3 Headroom Rule

The Lo/Ro formula can exceed full scale when several channels are hot. This
package must not add an undocumented limiter or compressor inside the callback.

Required behavior:

1. Preserve the mathematically specified Lo/Ro sum.
2. Track peak/clip risk through existing bounded level telemetry.
3. If monitor gain is added, make it an explicit prepared scalar with smoothing
   or a bounded ramp, not a hidden normalization step.
4. Any future limiter must be a separate named monitor policy with tests and
   realtime-safety review.

### 6.4 Current Code Audit Target

Current `vlc2ss_monitor_downmix.c` already implements mono duplicate, stereo
pass-through, center -3 dB, LFE exclusion by omission, and same-side surround
folding.

The implementation must be audited against the supplied Dolby/ITU rule for
layouts containing both side and rear surround channels. The current code uses
`-6 dB` per left/right surround when both middle and rear channels are present.
This must either be corrected to the selected Lo/Ro contract above or defended
by a clearly named alternate policy. For this package, the required answer is
correction, not silent divergence.

## 7. Realtime Architecture Compliance Plan

This package adheres to the supplied real-time master standard as follows.

### 7.1 Three-Plane Split

Realtime Plane:

- `Play()` receives decoded VLC blocks.
- It converts input to preallocated float buffers.
- It computes Lo/Ro monitor samples with bounded loops.
- It pushes monitor samples into existing bounded meter-source paths.
- It may write monitor samples into a preallocated SPSC handoff only if that
  handoff operation is fixed-capacity and bounded.
- It never opens devices, probes routes, logs strings, allocates, locks, or
  waits.

Preparation Plane:

- Reads active profile.
- Validates monitor device UID, sample rate, channel range, and overlap rules.
- Allocates/touches all monitor buffers and handoff storage before playback.
- Opens/closes CoreAudio monitor stream outside `Play()`.
- Handles stream restart after profile changes.
- Converts route/probe results into prepared state.

Control/UI/Telemetry Plane:

- `vlc2ssgui`, CLI, diagnostics, and route-test buttons observe telemetry and
  send local control commands.
- They never become required for callback completion.
- They may lag, disconnect, or fail without blocking the audio callback.

### 7.2 Callback-Reachable Rules

Every new callback-reachable function must carry a comment block like:

```c
// RT-safe: yes
// Allocates: no
// Blocks: no
// Throws: no
// Called from audio thread: yes
// Max work: O(frames * 2)
```

Callback-reachable code may do only:

- fixed-size DSP math over `frames * channels`
- reads from prepared immutable config or scalar fields
- writes to preallocated output buffers
- bounded push into a fixed-capacity handoff
- bounded meter-source updates
- relaxed counter updates

Callback-reachable code must not do:

- `malloc`, `calloc`, `realloc`, `free`, `vlc_alloc`, or hidden allocation
- mutex acquisition or condition waits
- CoreAudio device discovery or stream creation
- file, console, network, or ordinary log I/O
- route queries
- JSON parsing
- GUI calls
- unbounded retry loops
- exception-style control flow

### 7.3 Handoff Pattern

The monitor stream must use the same architectural shape as the production
CoreAudio backend:

```text
Play() / realtime plane
  -> fixed-capacity monitor handoff
  -> CoreAudio monitor callback / backend adapter
  -> selected monitor CoreAudio device channels 0..1 or configured range
```

The handoff must have:

- fixed capacity sized from `max_block_frames`, sample rate, and configured
  latency
- explicit overflow policy
- underrun counters
- accepted/rejected frame counters
- no dynamic growth
- no spin waiting
- no callback dependence on the GUI or control socket

Overflow policy:

- If the monitor handoff is full, drop newest monitor frames for the monitor
  stream and increment `monitor_handoff_overrun_frames`.
- Do not block production render.
- Do not block the VLC audio callback.
- Do not affect Production Render Output.

Underrun policy:

- The monitor CoreAudio callback zero-fills missing frames.
- Increment `monitor_handoff_underrun_frames`.
- Report the condition in telemetry/diagnostics.

## 8. Required Implementation Shape

### 8.1 New or Extended C Modules

Expected files:

- `modules/audio_output/vlc2ss/vlc2ss_monitor_downmix.c`
- `modules/audio_output/vlc2ss/vlc2ss_monitor_downmix.h`
- `modules/audio_output/vlc2ss/vlc2ss_monitor_backend.c`
- `modules/audio_output/vlc2ss/vlc2ss_monitor_backend.h`
- `modules/audio_output/vlc2ss/vlc2ss_coreaudio_writer.c`
- `modules/audio_output/vlc2ss/vlc2ss_coreaudio_probe.c`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_schema.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c`
- `modules/audio_output/vlc2ss/vlc2ss_route_test.c`
- `modules/audio_output/vlc2ss.c`

The monitor backend can reuse existing CoreAudio probe/writer primitives only
where realtime safety is preserved. Do not merge monitor and production state
so tightly that one route can hide the other's failure.

### 8.2 Active Profile Fields

Existing fields:

```json
{
  "monitor_enabled": true,
  "monitor_coreaudio_device_uid": "...",
  "monitor_coreaudio_device_name_snapshot": "...",
  "monitor_output_channel_start": 0,
  "monitor_output_channel_count": 2,
  "monitor_downmix_policy": "dolby-loro-minus3db-v1"
}
```

Add only if needed:

```json
{
  "monitor_physical_output_enabled": false,
  "monitor_output_gain_db": 0.0,
  "monitor_output_safe_level_gate": true
}
```

Default must remain safe:

- physical monitor output off unless explicitly enabled
- no device write without active profile validation
- no system output mutation

### 8.3 Telemetry Schema Additions

Add monitor backend diagnostics separate from production backend diagnostics.
Do not overload existing `backend_*` fields, because those currently describe
the production backend.

Suggested fields:

```text
monitor_backend_diagnostics_available
monitor_backend_physical_output_enabled
monitor_backend_stream_open
monitor_backend_handoff_ready
monitor_backend_callback_ready
monitor_backend_device_output_channels
monitor_backend_configured_channel_start
monitor_backend_configured_channel_count
monitor_backend_device_nominal_sample_rate
monitor_backend_device_sample_rate_match
monitor_backend_selected_device_uid
monitor_backend_name_snapshot
monitor_backend_actual_device_name
monitor_backend_handoff_write_count
monitor_backend_handoff_read_count
monitor_backend_handoff_overrun_frames
monitor_backend_handoff_underrun_frames
monitor_backend_callback_count
monitor_backend_accepted_frames
monitor_backend_rejected_frames
monitor_backend_state
monitor_backend_message
monitor_physical_proof
```

Monitor route state values:

```text
disabled
preview-only
starting
active
failed
muted
stale
```

Rules:

- `preview-only`: downmix and meters exist, no physical stream open.
- `active`: physical monitor stream open and accepting frames.
- `monitor_physical_proof=1`: only after an approved audible `monitor_lr`
  route test or equivalent capture proof.
- Production `backend_physical_proof` remains separate.

### 8.4 GUI Requirements

Update `vlc2ssgui` without replacing the approved Main / Settings /
Diagnostics shell.

Main:

- Show Monitor Output as one of:
  - `disabled`
  - `preview-only`
  - `active`
  - `failed`
  - `muted`
  - `stale`
- Keep Monitor L/R meters connected to actual `monitor_levels`.
- Add a clear physical-output indicator only when monitor backend telemetry says
  stream open/active.
- Do not imply monitor speaker proof from meter activity alone.

Settings:

- Keep monitor device/range controls.
- Add an explicit physical monitor enable gate if the implementation adds
  `monitor_physical_output_enabled`.
- Show the selected downmix policy as `Dolby/ITU Lo/Ro -3 dB, LFE excluded`.
- If the user changes monitor route settings, use safe restart/reload controls;
  no direct callback mutation.

Diagnostics:

- Show monitor probe facts separately from production backend facts.
- Show monitor backend facts separately from production backend facts.
- Show `route_test monitor_lr` result and exact message.
- Preserve copyable text output for all new monitor fields.

Flowchart:

- Change `Physical monitor route` from `Not built` to the correct state only
  after implementation and tests pass.
- Keep `Monitor preview, not production proof` wording.
- Add a visible distinction between `monitor meters active` and `monitor
  speakers active`.

### 8.5 Route Tests

Current monitor route test result:

```text
message=monitor_preview_only_no_physical_backend
route_test_state=validation_only
route_test_result=not_run
physical_proof=0
```

Target behavior after this package:

- If monitor disabled: `monitor_disabled`.
- If monitor physical output disabled: `monitor_preview_only_no_physical_backend`.
- If monitor physical output enabled but stream not open: `monitor_stream_not_open`.
- If stream open but operator has not approved test: `operator_gate_required`.
- If approved, play a low-level left/right route test through the monitor
  stream and report:
  - target
  - expected route
  - channel index/range
  - safe level
  - start time
  - stop time
  - operator approval
  - result
  - physical proof bit

Route test audio must be generated outside the normal callback path or queued as
a bounded prepared command. Do not synthesize or schedule unbounded route-test
work inside `Play()`.

## 9. Implementation Slices

### Slice 0: Inventory And Baseline Proof

Goal: preserve current user work and capture baseline behavior.

Steps:

1. Run `git status --short`.
2. Run `git diff --stat`.
3. Read the current active profile.
4. Capture one live telemetry JSON snapshot if VLC is running.
5. Run live control commands when provider socket exists:
   - `probe_monitor_route`
   - `probe_production_route`
   - `route_test monitor_lr`
   - `backend_diagnostics`
6. Record the result in a short implementation note or commit message.

Acceptance:

- Dirty worktree is understood and not overwritten.
- Baseline confirms whether monitor is `preview-only`.
- No physical stream is opened by this slice.

### Slice 1: Downmix Contract Correction And Tests

Goal: make the stereo downmix mathematically match the selected Dolby/ITU Lo/Ro
policy.

Steps:

1. Add code comments to `vlc2ss_monitor_downmix_stereo_f32()` documenting:
   - policy name
   - callback safety
   - coefficient source
   - LFE exclusion
   - max work
2. Correct 7.1/side/rear handling to match the selected Lo/Ro contract.
3. Add focused tests for:
   - mono duplicate
   - stereo pass-through
   - 3/2 or 5.1 Lo/Ro coefficients
   - LFE exclusion
   - 7.1 side/rear fold behavior
   - unknown-layout stereo fallback
   - zero/null/empty safety paths where appropriate
4. Add tests that verify no hidden normalization or limiter is applied.

Acceptance:

- Tests prove the exact formulas in Section 6.
- Existing 5.1 behavior remains compatible except where the prior behavior
  diverged from the selected policy.
- No allocation, locks, I/O, or route queries are introduced in the downmix
  function.
- Callback-safety annotation exists.

### Slice 2: Monitor Backend Preparation Plane

Goal: build the non-realtime monitor backend lifecycle.

Steps:

1. Add `vlc2ss_monitor_backend_*` module or an equivalent separated monitor
   backend adapter.
2. Validate monitor CoreAudio UID/range/sample-rate before playback.
3. Reject invalid monitor ranges before stream start.
4. Reject same-device production/monitor overlap unless explicitly supported
   and proven safe.
5. Allocate and touch monitor handoff buffers before playback.
6. Open the monitor stream only when:
   - monitor is enabled
   - physical monitor output is enabled
   - route probe passes
   - operator gate or explicit configuration allows the selected device
7. Keep monitor stream lifecycle independent from production stream lifecycle,
   while ensuring clean shutdown on VLC output stop.

Acceptance:

- `monitor_route_state` can truthfully distinguish `preview-only`, `starting`,
  `active`, and `failed`.
- Invalid monitor route fails monitor output without redefining production.
- No monitor stream opens by default.
- No system output device is changed.

Execution note, 2026-06-11:

- Added `vlc2ss_monitor_backend` as the separated monitor preparation module.
- Added the off-by-default `vlc2ss-enable-physical-monitor-output` flag.
- Wired monitor preparation into `Start()` before telemetry publication.
- Default monitor state remains `preview-only`; physical monitor preparation can
  report `starting` or `failed` without opening a stream.
- Added deterministic unit coverage for preview-only default, valid prepared
  state, invalid monitor range, and same-device production/monitor overlap.

### Slice 3: Realtime Monitor Handoff

Goal: feed the monitor CoreAudio callback without violating callback rules.

Steps:

1. Add a fixed-capacity SPSC or equivalent handoff for stereo monitor frames.
2. Size capacity during prepare/start.
3. Define and test overflow/underrun policy.
4. In `Play()`, after computing `monitor_f32_stereo`, push frames into the
   monitor handoff only if physical monitor output is active.
5. If push fails, drop monitor frames and increment counters.
6. Do not block production backend writes.
7. Do not block `Play()`.

Acceptance:

- Callback-facing push is bounded.
- No spin waiting.
- No allocation in `Play()`.
- Production output continues if monitor handoff overruns.
- Monitor stream zero-fills underruns.
- Telemetry exposes counters.

Execution note, 2026-06-11:

- Added bounded realtime push into the prepared monitor handoff after monitor
  downmix computation in `Play()`.
- Added callback-style monitor handoff read with underrun zero-fill.
- Added monitor handoff counters for writes, reads, overrun frames, underrun
  frames, callback count, accepted frames, and rejected frames.
- Added deterministic unit coverage for normal push/read, underrun zero-fill,
  and overflow/drop accounting.
- Shared-memory/GUI exposure of the monitor-specific counters remains assigned
  to the telemetry surfacing slice so the C schema and Swift bridge can migrate
  together.

### Slice 4: Monitor CoreAudio Callback Write

Goal: make selected monitor speakers actually receive stereo PCM.

Steps:

1. Reuse audited CoreAudio writer primitives or add a small monitor-specific
   writer.
2. The CoreAudio callback drains stereo monitor frames from the handoff.
3. It writes only the configured monitor channel range.
4. It zero-fills unmanaged channels and underruns.
5. It publishes callback counters and stream state to non-realtime diagnostics.
6. It handles pause/flush/drain/stop consistently.

Acceptance:

- Stream opens on the selected monitor device when explicitly enabled.
- Accepted frame counters increase while VLC plays.
- Underruns are counted and zero-filled.
- No production backend state is overwritten by monitor backend state.
- No physical proof is claimed yet.

Execution note, 2026-06-11:

- Added a monitor-owned CoreAudio IOProc path that is separate from the
  production CoreAudio writer state.
- `vlc2ss_monitor_backend_start()` remains guarded by the explicit physical
  monitor output flag and reports monitor-only failure states without aborting
  production output.
- The monitor callback drains the preallocated stereo handoff into preallocated
  scratch storage, zero-fills the whole hardware output buffer first, and writes
  only the configured two-channel monitor range.
- Unmanaged hardware channels and underrun frames are silent.
- Pause, flush, drain, and stream teardown discard monitor handoff state so stale
  monitor audio is not replayed after transport transitions.
- Added focused unit coverage for callback scratch preparation, handoff discard,
  and failure-closed CoreAudio start behavior with no physical proof claim.
- Verified with:
  - `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss`
  - `ninja -C build-tests-v2 modules/libvlc2ss_plugin.dylib`
  - `git diff --check modules/audio_output/vlc2ss/vlc2ss_monitor_backend.c modules/audio_output/vlc2ss/vlc2ss_monitor_backend.h modules/audio_output/vlc2ss.c test/modules/audio_output/vlc2ss.c vlc2ss_physical_monitor_downmix_coreaudio_codex_work_package.md`

### Slice 5: Telemetry, CLI, And GUI Surfacing

Goal: make the new monitor backend state visible and hard to misread.

Steps:

1. Extend telemetry schema for monitor backend diagnostics.
2. Extend `vlc2ss-telemetry-dump` JSON and text output.
3. Extend Swift telemetry bridge structs.
4. Extend `TelemetrySnapshot`, `TelemetryReader`, `VUMeterDataModel`, and
   diagnostics models.
5. Update Main, Settings, and Diagnostics surfaces.
6. Add tests for:
   - schema parsing
   - unavailable fields
   - active monitor backend state
   - preview-only state
   - failed monitor backend state
   - copy diagnostics output

Acceptance:

- Operator can tell whether monitor meters are active but speakers are not.
- Operator can tell whether monitor speakers are active.
- Diagnostics separate production backend and monitor backend.
- GUI does not flicker or imply proof from meters.

Execution note, 2026-06-11:

- Bumped telemetry schema to v7 and added `monitor_backend_*` fields separate
  from production `backend_*` fields.
- Published monitor backend diagnostics from startup and the playback loop,
  including physical-output enable state, stream-open state, proof state,
  device/range facts, handoff counters, route state, and route message.
- Extended `vlc2ss-telemetry-dump` JSON and text output with monitor backend
  diagnostics.
- Extended the Swift telemetry bridge, `TelemetryReader`, `TelemetrySnapshot`,
  raw publish signature, diagnostics bundle text, and Diagnostics Route Facts
  rows.
- Added focused C and Swift tests for monitor backend schema publication,
  Swift model defaults/round trip, ABI sizes, and copy diagnostics output.
- Verified with:
  - `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss`
  - `ninja -C build-tests-v2 modules/libvlc2ss_plugin.dylib bin/vlc2ss-telemetry-dump`
  - `swift test --package-path extras/vlc2ss/vlc2ssgui`

### Slice 6: Route-Test Audio And Operator Gate

Goal: provide a safe audible monitor route test.

Steps:

1. Add a low-level `monitor_lr` route-test generator.
2. Require explicit operator approval before playing test audio.
3. Keep test duration bounded.
4. Keep test level conservative and visible.
5. Record route-test start/stop timestamps.
6. Report whether the test was played, not played, failed, or operator-gated.
7. Set `monitor_physical_proof=1` only after operator-approved success or an
   equivalent captured-output proof.

Acceptance:

- `route_test monitor_lr` no longer returns
  `monitor_preview_only_no_physical_backend` when physical monitor output is
  enabled and stream-ready.
- Without approval, route test remains not-run and safe.
- With approval, the route test is audible at the selected monitor speakers.
- Physical proof remains route-specific and separate from production proof.

Completed in Slice 6:

- Added structured route-test approval parsing in the control server:
  `route_test monitor_lr` remains safe and unapproved, while
  `route_test monitor_lr approve=1` is the explicit operator-approved command.
- Extended route-test validation so monitor output reports distinct states for
  preview-only backend, stream-not-open, operator-gated, ready-to-play, played,
  and failed cases.
- Added a bounded, low-level Monitor L/R generator in the monitor backend. It
  writes left, silence, then right into the existing monitor handoff consumed by
  the CoreAudio IOProc, instead of creating a second audio route.
- Recorded start/stop Unix millisecond timestamps and route-test result state.
- Kept proof route-specific: `physical_proof=1` is set only after the approved
  test sequence is accepted by the open monitor stream and monitor callback
  consumption is observed.
- Updated the GUI route-test control so the Monitor L/R button sends the
  explicit approval command and parses the new played/operator-gated states.
- Added focused C and Swift tests for approval gating, ready/play states,
  route-test handoff writes, timestamps, proof propagation, command value, and
  reply parsing.
- Verified with:
  - `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss`
  - `ninja -C build-tests-v2 modules/libvlc2ss_plugin.dylib bin/vlc2ss-telemetry-dump`
  - `swift test --package-path extras/vlc2ss/vlc2ssgui`

### Slice 7: Regression And Stress Gates

Goal: prove the feature does not violate realtime safety or existing behavior.

Required commands:

```sh
meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
git diff --check
```

Stable VLC deployment gate, before installed-package work:

```sh
scripts/verify-stable-vlc-baseline.sh --require-source --source /path/to/vlc-3.0.23
```

Additional required checks:

- Callback-impact report listing every new callback-reachable function.
- Allocation audit for callback-reachable code.
- Lock/I/O audit for callback-reachable code.
- Boundary tests for block sizes and sample rates.
- Handoff overflow and underrun tests.
- Monitor route probe tests.
- `monitor_lr` route-test state tests.
- GUI snapshot or screenshot evidence if visual labels change.

Acceptance:

- All available tests pass or failures are recorded with exact command, exit
  status, and first relevant error.
- No callback-unsafe operation is introduced.
- Monitor physical output is audible only through explicit opt-in.
- Production output behavior is unchanged except for added independent monitor
  telemetry and diagnostics.

Completed in Slice 7:

- Ran the required `build-v2` compile gate:
  - `meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play`
  - Result: passed.
  - Note: the build emitted two existing `vlc2ss_backend_file.c` short-sleep
    warnings; the new monitor callback and route-test code did not emit new
    warnings.
- Ran the required focused native test:
  - `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs`
  - Result: passed.
- Ran the required GUI/headless smoke gate:
  - `extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh`
  - Result: passed.
  - Covered Swift tests, app bundle build, file-backend smoke,
    `equal_mono_31` telemetry smoke, renderer-control smoke, and 5.1 smoke.
- Ran the required diff hygiene gate:
  - `git diff --check`
  - Result: passed.
- Stable VLC deployment gate was not run because this slice did not perform
  installed-package work and no stable VLC 3.0.23 source path was supplied.

Realtime/callback audit:

- Callback-reachable functions introduced or touched for the monitor physical
  path:
  - `MonitorIOProc`
  - `zero_coreaudio_output_buffers`
  - `coreaudio_output_frame_count`
  - `vlc2ss_monitor_backend_read_interleaved_rt`
  - `copy_monitor_scratch_to_coreaudio_buffers`
  - atomic counter/load/store helpers used by the ring and diagnostics
- Callback allocation audit: no callback-reachable code allocates. The monitor
  handoff buffer and callback scratch buffer are allocated during backend
  preparation, before stream start.
- Callback lock audit: no callback-reachable code takes a mutex or waits on a
  condition.
- Callback I/O audit: the callback does not log, format strings, touch files,
  use sockets, call GUI code, call telemetry/control-server code, or call
  CoreAudio device discovery/configuration APIs.
- Callback max work: zero all CoreAudio output buffers, compute requested frame
  count, copy at most the requested stereo monitor frames out of the handoff
  ring into preallocated scratch, then copy only the configured monitor L/R
  channels into the CoreAudio output buffers.
- `Play()` added work: one bounded stereo downmix, monitor meter push, and a
  bounded two-channel handoff copy when monitor backend preparation succeeded.
  Production render/write behavior remains on the existing path.
- Handoff capacity: prepared as at least `max_block_frames * 2`, normally
  `max_block_frames * 4`, and raised to configured latency frames plus one
  block when that is larger.
- Handoff full behavior: producer push fails closed, increments overrun and
  rejected-frame counters, and does not block the audio thread.
- Callback underrun behavior: missing monitor frames are zero-filled, underrun
  and rejected-frame counters are incremented, and the callback still returns
  `noErr` to CoreAudio.
- Route/probe/device changes remain outside the callback: device lookup,
  format/range validation, IOProc creation, IOProc start/stop, and route-test
  command handling all occur outside `MonitorIOProc`.
- Route-test proof gate: `physical_proof=1` is still false until physical
  monitor output is enabled, the monitor stream is open, the operator-approved
  route test is accepted by the handoff, and monitor callback consumption is
  observed.
- Denormal risk: the Lo/Ro downmix and route-test generator are feed-forward
  scalar operations with no recursive filter state; no denormal-sensitive
  feedback path was introduced.

## 10. Realtime Safety Checklist

Before merging any implementation from this package, answer these in the commit
or closeout note:

- Which functions are callback-reachable?
- Which new buffers are preallocated?
- What is the max work in `Play()`?
- What is the handoff capacity?
- What happens when the handoff is full?
- What happens when the monitor callback underruns?
- Does the callback allocate?
- Does the callback lock?
- Does the callback call CoreAudio device APIs?
- Does the callback log or format strings?
- Does the callback depend on GUI/telemetry/control socket progress?
- Are denormals considered for the new DSP path?
- Are all route/probe/device changes outside the callback?
- Are physical proof bits still false until a real proof gate passes?

Any answer that violates the supplied master standard blocks the slice.

## 11. Expected Final State

After this package is complete:

- `dolby-loro-minus3db-v1` is mathematically documented and tested.
- Monitor L/R downmix follows official Lo/Ro-style coefficients.
- `Studio Display Speakers` or another selected monitor device can receive real
  stereo monitor PCM when explicitly enabled.
- Monitor meters and monitor speakers are visibly separate in the GUI.
- Monitor route proof is separate from production route proof.
- Production CoreAudio output remains independently routed to the production
  device.
- No callback-unsafe operation has been added.
- The flowchart no longer implies the physical monitor route is missing once
  implementation and validation land.

## 12. Human Verification Required

Physical monitor output requires human-side verification:

1. Confirm selected monitor device and channel range.
2. Confirm safe speaker/headphone volume.
3. Approve `monitor_lr` route test.
4. Confirm left test is heard on left monitor.
5. Confirm right test is heard on right monitor.
6. Confirm ordinary VLC playback is audible through the monitor route when
   physical monitor output is enabled.

Do not mark `monitor_physical_proof=1` without this gate or an equivalent
captured-output proof.
