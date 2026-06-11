# VLC2SS Real-Time Audio Compliance Audit Plan

Date: 2026-06-10
Status: plan only
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`
Scope: VLC `vlc2ss` audio-output module, renderer path, telemetry path, backend path, CoreAudio production-readiness path, and `vlc2ssgui` visibility boundaries

## 1. Purpose

This document defines a methodical audit plan for checking whether VLC2SS
complies with real-time audio software requirements.

The audit must answer one question clearly:

```text
Can VLC2SS process and deliver audio without violating real-time audio callback
constraints, while accurately representing what has and has not been proven?
```

The audit is deliberately stricter than a smoke test. A smoke test can prove
that audio flowed once. This audit must prove that the implementation, runtime
behavior, lifecycle handling, telemetry, backend handoff, and operator claims
are compliant or identify exact gaps that prevent a compliance claim.

## 2. Non-Negotiable Audit Boundaries

- Do not write or modify source code during the audit pass.
- Do not discard or revert dirty worktree changes.
- Do not patch `/Applications/VLC.app`.
- Do not copy a plugin into an installed VLC app during the audit.
- Do not change the user's system audio output.
- Do not open a real CoreAudio production stream without explicit approval and
  a named test device/range.
- Do not claim Sonic Sphere hardware proof from null, file, dry-run, monitor,
  or GUI-only tests.
- Do not treat monitor-output proof as production-output proof.
- Do not treat visible meter movement as proof of callback safety.
- Do not treat source review as sufficient for full compliance without runtime
  measurements.

If an audit step discovers a defect, record it as a finding. Do not fix it in
the audit branch unless a separate implementation task is opened and approved.

## 3. Compliance Definition

VLC2SS can be called fully compliant only when all required gates below pass.

### 3.1 Hard Real-Time Callback Compliance

The audio callback path must not perform operations with unbounded or
unpredictable latency. For VLC2SS, the primary callback surface is
`Play()` in `modules/audio_output/vlc2ss.c` and every function it calls before
returning.

Pass criteria:

- No allocation, deallocation, resize, or reference-count operation that can
  allocate in `Play()` or its transitive call graph.
- No blocking locks, mutex waits, condition waits, thread joins, semaphores, or
  dispatch waits in `Play()` or its transitive call graph.
- No file I/O, network I/O, device discovery, directory scans, shared-memory
  creation/mapping, registry writes, JSON parsing/formatting, logging, UI calls,
  process spawning, or dynamic module loading in `Play()` or its transitive call
  graph.
- All loops in `Play()` are bounded by block frames, configured maximum block
  frames, input channels, output channels, or fixed-size queue capacity.
- All `Play()` data structures are preallocated by `Start()` or earlier.
- Failure handling inside `Play()` is bounded and does not wait for recovery.

### 3.2 Audio Lifecycle Compliance

VLC2SS must respect the VLC audio-output lifecycle:

- `Open`
- `Start`
- `Play`
- `Pause`
- `Flush`
- `Drain`
- `Stop`
- `Close`

Pass criteria:

- Allocation and setup happen in `Open`, `Start`, or explicit non-real-time
  setup paths.
- Teardown happens in `Stop`, `Close`, or non-real-time backend shutdown paths.
- `Flush` resets renderer, backend, timing, stream generation, and pending
  telemetry state without causing stale audio to be reported as current.
- `Drain` does not block the audio callback.
- `Pause` and resume preserve timing correctness and do not report invalid
  timing while paused.
- Restart-required control actions are surfaced and are not applied by mutating
  active audio topology in place from the callback.

### 3.3 Device And Route Compliance

For production output, VLC2SS must prove actual CoreAudio device behavior, not
only configuration intent.

Pass criteria:

- The selected device identity is verified by UID/name snapshot before stream
  open.
- The selected device exposes the required channel capacity for the configured
  production range.
- The selected sample rate and stream format are proven compatible.
- The stream fails closed if channel count, sample rate, format, or device
  identity cannot be proven.
- Production logical channels 0..29 route to Sonic Sphere dome outputs 1..30.
- Production logical channel 30 routes to sub/LFE.
- Optional physical channels above logical channel 30 remain silent unless a
  route contract explicitly assigns them.
- Monitor output is separately classified as preview/confidence output.

### 3.4 Telemetry And Metering Compliance

VLC2SS currently exposes raw sample peak/RMS telemetry. That is not the same as
standards-backed loudness, true peak, VU, or PPM metering.

Pass criteria:

- Raw peak/RMS telemetry is labeled as raw level telemetry, not LUFS, dBTP,
  VU, PPM, or standards-compliant metering.
- Telemetry publication never runs on the audio callback path except for
  bounded queue/ring writes and atomic counter updates.
- Shared-memory writer ownership, reader coherence, schema validation, stale
  provider handling, and fixed-size string behavior are verified.
- GUI meters agree with `vlc2ss-telemetry-dump` for the same live provider.
- Any future loudness/true-peak claim must cite and test against an accepted
  implementation of the relevant standard, such as EBU R128 / ITU-R BS.1770
  through VLC meter APIs or a proven library.

### 3.5 Claim Compliance

Every user-visible claim must match evidence.

Pass criteria:

- Null/file backend proof is labeled local development proof.
- CoreAudio dry-run/probe proof is labeled device capability/probe proof.
- Real CoreAudio stream proof is labeled stream-open proof only until route
  output is externally verified.
- Sonic Sphere hardware proof is claimed only after site route/channel tests
  pass on the physical system.
- Distribution claims target the stable desktop VLC baseline, currently VLC
  3.0.23. `/Applications/VLC.app` was verified on 2026-06-10 as VLC 3.0.23.
- The local 4.x checkout, `build-v2`, and VLC 4.x plugin artifacts are
  deprecated for install, packaging, and distribution.

## 4. Standards And Reference Baseline

Before issuing a final compliance verdict, the auditor must record the exact
reference versions used. Use official/current references wherever possible.

Minimum baseline categories:

1. Platform callback rules
   - Apple/Core Audio render callback and HAL I/O thread guidance.
   - Audio Unit render-thread restrictions where applicable.

2. Cross-platform callback discipline
   - PortAudio callback restrictions.
   - JACK-style real-time callback rules.
   - General pro-audio real-time rules: no allocation, no blocking, no file or
     network I/O, no logging, no Objective-C/Swift/UI work, no unpredictable
     syscalls on the real-time path.

3. Host lifecycle
   - VLC audio-output lifecycle and timing/drain semantics.
   - VLC sample format and channel-layout behavior.

4. Language/runtime safety
   - C11/C17 atomics and data-race rules.
   - POSIX thread and scheduler behavior for non-real-time worker threads.

5. Metering and loudness standards, only if VLC2SS claims them
   - ITU-R BS.1770 family.
   - EBU R128.
   - Relevant true-peak, VU, PPM, or broadcast-meter documents.

6. Deployment and route proof
   - macOS CoreAudio device/channel layout behavior.
   - Dante Virtual Soundcard or selected multichannel interface documentation.
   - Site route contract for the Sonic Sphere deployment.

## 5. Audit Evidence Package

Create one audit evidence folder per run. Suggested path:

```text
audit/vlc2ss-realtime-compliance-YYYY-MM-DD/
```

Every audit run should contain:

- `README.md`: audit date, auditor, machine, branch/commit, dirty-tree summary.
- `standards-references.md`: official reference versions and links or local
  document names.
- `worktree-state.txt`: `git status --short` output.
- `source-map.md`: audited files and call graph.
- `banned-operations-scan.md`: static scan results.
- `callgraph-review.md`: manual review of `Play()` and all transitive callees.
- `allocation-review.md`: allocation/deallocation proof.
- `lock-wait-review.md`: lock/wait proof.
- `backend-review.md`: null, file, CoreAudio, and monitor route findings.
- `telemetry-review.md`: telemetry ownership, coherence, schema, and GUI/CLI
  agreement findings.
- `runtime-measurements.md`: callback timing, overrun/drop counters, stress
  results, and profiler summaries.
- `hardware-route-review.md`: site route proof or explicit not-tested status.
- `findings.md`: all findings with severity and evidence.
- `compliance-matrix.md`: final pass/fail/NA table.

## 6. Severity Model

Use these severity labels:

- `Blocker`: prevents any real-time compliance claim.
- `Major`: prevents full compliance or production-readiness, but may allow a
  narrower local-development claim.
- `Minor`: should be corrected, but does not invalidate the core compliance
  claim if documented.
- `Info`: useful observation or evidence note.

Use these result labels:

- `Pass`: evidence proves the criterion.
- `Fail`: evidence disproves the criterion.
- `Not Tested`: the audit did not run the required check.
- `Not Applicable`: the feature is outside current scope and no claim is made.
- `Deferred`: valid criterion, intentionally left to a later approved audit.

Full compliance requires no `Fail`, no `Not Tested`, and no `Deferred` on any
required criterion.

## 7. Phase 0 - Worktree And Scope Freeze

Goal: make sure the audit starts from a known state without touching user work.

Steps:

1. Record the current path and branch.
2. Record `git status --short`.
3. Record the current commit hash.
4. List untracked files separately from modified tracked files.
5. Identify which files are part of the VLC2SS audio path, GUI, docs, tests,
   packaging, or unrelated local artifacts.
6. Decide whether the audit evaluates the dirty tree as-is, a named commit, or
   a later clean checkpoint.
7. Record that decision in the evidence package.

Acceptance:

- The audit baseline can be recreated.
- Dirty worktree files are not silently ignored.
- No files are staged, reverted, deleted, or edited.

## 8. Phase 1 - Claims Inventory

Goal: list every claim that needs proof.

Steps:

1. Read and summarize claims in:
   - `vlc2ss_vlc_system_prd.md`
   - `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md`
   - `vlc2ss_coreaudio_production_deployment_codex_work_package.md`
   - `vlc2ss_headless_all_mono_meter_regression_plan.md`
   - `modules/audio_output/vlc2ss/README.md`
   - `extras/vlc2ss/vlc2ssgui/README.md`

2. Classify each claim as:
   - implementation claim
   - real-time safety claim
   - backend claim
   - telemetry claim
   - GUI/operator claim
   - production-route claim
   - hardware/site claim
   - packaging/distribution claim

3. Mark the required proof type for each claim:
   - source review
   - automated local test
   - profiler/runtime measurement
   - device probe
   - real stream-open test
   - physical route/channel test
   - external standards reference

Acceptance:

- No claim is accepted without a matching proof type.
- Hardware/site claims are explicitly marked unproven unless physical route
  evidence exists.

## 9. Phase 2 - Real-Time Hot-Path Map

Goal: identify the exact callback call graph that must obey hard real-time
rules.

Primary entrypoint:

```text
modules/audio_output/vlc2ss.c: Play()
```

Known direct or nearby surfaces to include:

- `Start()`
- `Stop()`
- `Pause()`
- `Flush()`
- `Drain()`
- `vlc2ss_pcm_to_f32_interleaved`
- `vlc2ss_monitor_downmix_stereo_f32`
- `vlc2ss_kernel_package_render_f32_interleaved`
- `vlc2ss_channelmap_Apply`
- `vlc2ss_renderer_process_f32_interleaved`
- `vlc2ss_level_stats_compute_deferred_with_monitor`
- `vlc2ss_telemetry_publisher_push_stats_rt`
- `vlc2ss_telemetry_publisher_note_rendered_frames_rt`
- `vlc2ss_telemetry_publisher_set_file_ring_overrun_count`
- `vlc2ss_telemetry_publisher_set_backend_diagnostics`
- `vlc2ss_backend_write_f32_interleaved`
- `vlc2ss_backend_get_overrun_count`
- `vlc2ss_backend_get_diagnostics`
- `vlc2ss_timing_AfterWrite`

Steps:

1. Build a manual call graph from `Play()`.
2. For every direct callee, inspect all transitive callees.
3. Mark every function as one of:
   - real-time callback path
   - setup/teardown path
   - worker thread path
   - GUI/control path
   - test/tool path
4. Record any ambiguous function and require manual review.

Acceptance:

- The call graph includes all possible renderer, kernel, backend, timing, and
  telemetry branches reachable from `Play()`.
- No setup-only function is accidentally reachable from `Play()`.

## 10. Phase 3 - Static Banned-Operation Audit

Goal: prove forbidden operations are absent from `Play()` and its transitive
call graph.

Audit the callback path for these banned operations:

- Memory allocation and deallocation:
  - `malloc`
  - `calloc`
  - `realloc`
  - `free`
  - `vlc_alloc`
  - `strdup`
  - `asprintf`
  - any function documented to allocate internally

- File and filesystem I/O:
  - `open`
  - `fopen`
  - `read`
  - `write`
  - `fread`
  - `fwrite`
  - `fflush`
  - `fsync`
  - `close`
  - `stat`
  - `opendir`
  - `readdir`
  - `mkdir`
  - `unlink`

- IPC, shared memory, and process/system work:
  - `shm_open`
  - `mmap`
  - `munmap`
  - socket accept/connect/send/recv
  - process spawning
  - dynamic library loading
  - registry/lease file writes

- Blocking synchronization:
  - `vlc_mutex_lock`
  - `pthread_mutex_lock`
  - condition variables
  - semaphores
  - thread creation
  - thread join
  - blocking dispatch calls

- Logging and UI:
  - `msg_*`
  - `printf`
  - `fprintf`
  - `syslog`
  - `os_log`
  - Objective-C/Swift/AppKit/SwiftUI calls
  - pasteboard or window APIs

- Unbounded parsing or formatting:
  - JSON parsing
  - XML parsing
  - YAML parsing
  - `snprintf` used for dynamic text in the callback
  - directory-based renderer discovery

Steps:

1. Search the repo for each banned operation.
2. Filter findings to the `Play()` transitive call graph.
3. For every match, classify:
   - not reachable from callback
   - setup-only
   - worker-thread-only
   - callback-reachable and compliant by proof
   - callback-reachable violation
4. Record line references and rationale.

Acceptance:

- Every banned-operation match has a classification.
- Any callback-reachable banned operation is a `Blocker` unless proven to be a
  false positive.

## 11. Phase 4 - Allocation And Buffer-Capacity Audit

Goal: prove all callback buffers are allocated before playback and bounded.

Steps:

1. Inspect `Start()` and related setup helpers.
2. Inventory all buffers used by `Play()`:
   - input conversion buffer
   - mapped input buffer
   - 31-channel output buffer
   - monitor stereo buffer
   - backend ring
   - telemetry stats queue
   - CoreAudio handoff ring if present
3. Verify each buffer has a fixed capacity.
4. Verify capacity is based on constants or validated config:
   - `VLC2SS_OUTPUT_CHANNELS`
   - `VLC2SS_MAX_INPUT_CHANNELS`
   - `VLC2SS_DEFAULT_MAX_BLOCK_FRAMES`
   - `VLC2SS_LEVEL_QUEUE_CAPACITY`
   - `VLC2SS_FILE_RING_FRAMES_DEFAULT`
5. Verify oversized VLC input blocks are chunked, not reallocated.
6. Verify failure to allocate during setup fails before `Play()` begins.
7. Verify all teardown and free operations happen outside `Play()`.

Acceptance:

- No callback allocation exists.
- Oversized blocks are handled by bounded chunking.
- Buffer sizing is documented and tested at boundary values.

## 12. Phase 5 - Lock, Wait, And Priority-Inversion Audit

Goal: prove the audio callback cannot block on shared state.

Steps:

1. Search for all locks and waits in VLC2SS files.
2. Map each lock/wait to a lifecycle path:
   - setup
   - stop
   - pause
   - flush
   - drain
   - control socket
   - telemetry worker
   - file writer worker
   - CoreAudio worker/callback
   - `Play()`
3. Verify `Play()` takes no locks.
4. Verify `Play()` does not wait for backend capacity.
5. Verify full backend rings produce bounded drop/reject behavior and counters.
6. Verify control-channel commands cannot hold locks needed by `Play()`.
7. Verify GUI polling cannot hold locks needed by `Play()`.

Acceptance:

- `Play()` is lock-free.
- Any lock that protects mutable config is only used outside `Play()`.
- No control or GUI operation can priority-invert the audio path.

## 13. Phase 6 - Bounded Work And Deadline Audit

Goal: prove worst-case callback work fits inside the audio block budget with
headroom.

Steps:

1. Define target test sample rates:
   - 44.1 kHz
   - 48 kHz
   - 96 kHz if intended for production
2. Define target buffer sizes:
   - 64 frames
   - 128 frames
   - 256 frames
   - 512 frames
   - 1024 frames
3. For each sample rate and buffer size, calculate callback budget:

```text
budget_seconds = frames / sample_rate
```

4. Measure callback-path duration under:
   - null backend
   - file backend
   - CoreAudio handoff/backend when implemented and approved
   - `equal_mono_31`
   - each production renderer family
   - static kernel mode
   - monitor downmix enabled
   - telemetry enabled
5. Record:
   - min
   - median
   - p95
   - p99
   - max
   - number of callbacks exceeding 25 percent of budget
   - number of callbacks exceeding 50 percent of budget
   - number of callbacks exceeding budget

Pass targets:

- Zero callbacks exceed the available block budget.
- p99 callback duration is below 25 percent of budget.
- max callback duration is below 50 percent of budget during normal operation.
- Any exception is a `Major` or `Blocker` depending on whether it can cause
  underrun/dropout.

Acceptance:

- Timing data exists for every claimed production path.
- Stress data includes renderer, monitor, telemetry, and backend combinations.

## 14. Phase 7 - Renderer And Kernel Audit

Goal: prove rendering is deterministic, bounded, and layout-safe.

Steps:

1. Audit built-in `equal_mono_31`:
   - includes all decoded input channels
   - writes exactly 31 output channels
   - does not clip, limit, allocate, log, or branch on external state
   - produces bit-identical values across all output channels for a given frame

2. Audit packaged renderer loader:
   - renderer JSON is loaded before playback
   - invalid renderer specs fail before `Play()`
   - target topology validates 30 dome outputs plus output 30 for sub/LFE
   - renderer/input mismatch fails before rendered audio is written
   - sparse-kernel processing is bounded by fixed renderer data

3. Audit static `.sskernel` path:
   - package validation happens outside `Play()`
   - matrix size and hash checks happen before playback
   - runtime matrix values are finite
   - VLC input role order matches package layout
   - unknown channel masks and unsupported layouts fail closed
   - matrix render loop is bounded by input sources, output count, and frames

4. Audit DSP state:
   - bass/low-pass state is initialized before playback
   - state persists across blocks where required
   - state resets on start and flush
   - state access is audio-thread-owned or otherwise race-free

Acceptance:

- Every renderer mode has source-review proof and deterministic fixture proof.
- Layout mismatch cannot silently downmix, drop, duplicate, or reorder channels.

## 15. Phase 8 - Backend Audit

Goal: prove each backend obeys its specific real-time contract.

### 15.1 Null Backend

Steps:

1. Verify write path is constant-time or bounded by frame count only.
2. Verify no file/device/IPC/logging work occurs.
3. Verify counters and synthetic clock behavior are correct.
4. Verify lifecycle calls do not leak state across playback sessions.

Pass criteria:

- Fully callback-safe.
- Suitable for lifecycle, timing, and telemetry tests only.

### 15.2 File Backend

Steps:

1. Verify `Play()` writes only to a preallocated ring.
2. Verify all disk I/O occurs on the file writer thread.
3. Verify full ring behavior is bounded and increments overrun counters.
4. Verify writer thread shutdown happens outside `Play()`.
5. Verify smoke/regression tests fail if file-ring overrun count is nonzero.

Pass criteria:

- Callback-safe file backend.
- Valid for deterministic raw output tests.
- Not valid as physical output proof.

### 15.3 CoreAudio Backend

Steps:

1. Separate these states in evidence:
   - route/profile configured
   - device discovered
   - capability probe passed
   - dry-run handoff passed
   - real CoreAudio stream opened
   - real callback accepted frames
   - physical route/channel test passed
2. Verify CoreAudio device open/start/stop is outside `Play()`.
3. Verify CoreAudio callback, if implemented, does not allocate, lock, log, or
   call back into GUI/control/profile code.
4. Verify audio-thread to CoreAudio callback handoff is lock-free or bounded.
5. Verify underrun/overrun counters are reported separately.
6. Verify stream-open proof is not treated as physical route proof.

Pass criteria:

- CoreAudio stream start is explicit opt-in until approved for production.
- Failure to prove route facts fails closed before playback.
- Physical route proof requires external or site-specific channel validation.

### 15.4 Monitor Output

Steps:

1. Verify monitor output is a deterministic stereo downmix.
2. Verify monitor output is not in the production route.
3. Verify monitor routing cannot silently replace production routing.
4. Verify monitor-only playback is labeled preview/confidence output.

Pass criteria:

- Monitor output is safe and truthful.
- Monitor proof is never used as Sonic Sphere production proof.

## 16. Phase 9 - Telemetry And Shared-Memory Audit

Goal: prove telemetry is callback-safe, coherent, and truthful.

Steps:

1. Verify callback path only pushes fixed-size stats records and atomics.
2. Verify provider registry and shared-memory setup happen outside `Play()`.
3. Verify publisher thread owns:
   - registry files
   - shared-memory creation and cleanup
   - heartbeat
   - snapshot publication
   - error strings
4. Verify reader owns:
   - provider discovery
   - shared-memory opening/mapping
   - schema validation
   - stale-provider classification
   - JSON/human formatting
5. Verify snapshot publication is coherent:
   - no torn reads
   - schema version is validated
   - fixed-size strings are NUL-terminated
   - stale providers are rejected or labeled stale
6. Verify telemetry drop counters are present and tested:
   - level stats drops
   - file ring overruns
   - backend underruns
   - backend overruns
   - rejected frames
7. Verify GUI and CLI show the same core facts for a live provider:
   - provider status
   - renderer
   - backend
   - input channel count
   - output channel count
   - rendered frames trend
   - timing report trend
   - route state
   - error state

Acceptance:

- Telemetry cannot block `Play()`.
- Telemetry cannot make unproven hardware claims.
- GUI display is a view of telemetry, not an extra proof source.

## 17. Phase 10 - Timing, Pause, Flush, Drain, Seek Audit

Goal: prove transport behavior remains correct across lifecycle edges.

Steps:

1. Test start from idle.
2. Test pause/resume repeatedly.
3. Test seek/flush during playback.
4. Test drain at natural EOF.
5. Test stop during playback.
6. Test restart after stop.
7. Test renderer/profile restart-required flow.
8. Verify stream generation increments where expected.
9. Verify stale frames do not survive flush.
10. Verify timing reports stop while paused.
11. Verify timing reports resume only after valid backend timing exists.
12. Verify `aout_DrainedReport()` is not reported early.

Acceptance:

- No stale audio or stale telemetry appears after flush/seek.
- Timing counters and stream generation match lifecycle expectations.
- Repeated lifecycle operations do not leak providers or stale registry entries.

## 18. Phase 11 - Data-Race And Thread-Safety Audit

Goal: prove cross-thread state is safe.

Steps:

1. Identify all threads:
   - VLC audio callback thread
   - VLC lifecycle/control thread(s)
   - file writer thread
   - telemetry publisher thread
   - telemetry reader process/thread
   - CoreAudio callback thread, if implemented
   - GUI poller thread(s)
   - control socket thread
2. Inventory shared state between each thread pair.
3. Classify each shared field as:
   - audio-thread-owned
   - immutable after `Start()`
   - atomic
   - protected by non-callback lock
   - SPSC ring data
   - unsafe/unknown
4. Run Thread Sanitizer where supported for non-real-time tests.
5. Run repeated lifecycle stress with telemetry reader and GUI polling active.
6. Confirm no data races, use-after-free, stale provider crashes, or torn
   snapshots.

Acceptance:

- No unprotected mutable state is shared with `Play()`.
- SPSC rings have documented producer/consumer ownership.
- Shutdown order cannot free buffers while a callback or worker still uses them.

## 19. Phase 12 - Audio Correctness And Layout Audit

Goal: prove the audio signal path preserves intended channel meaning.

Fixture matrix:

- mono
- stereo
- left-only stereo
- anti-phase stereo
- 5.1
- 7.1
- 5.1.2
- 7.1.4
- high-channel-count fixture within `VLC2SS_MAX_INPUT_CHANNELS`
- invalid/unsupported channel mask
- invalid renderer/input mismatch
- static kernel package fixture

Assertions:

- Decoded input channel count matches VLC-reported layout.
- VLC internal channel order is mapped exactly once.
- Renderer receives expected input channel order.
- Rendered output contains exactly 31 logical channels.
- LFE/sub behavior matches renderer or kernel policy.
- Unsupported layouts fail before writing production audio.
- No silent fallback to another renderer, null backend, or monitor route occurs.

Acceptance:

- Every supported layout has deterministic local proof.
- Unsupported layouts fail clearly and early.

## 20. Phase 13 - Runtime Stress And Soak Testing

Goal: prove the system remains stable over realistic duration and load.

Required local stress tests:

1. Short repeated lifecycle:
   - 100 start/play/stop cycles
   - null backend
   - telemetry enabled

2. File backend regression:
   - repeated deterministic fixtures
   - zero file ring overruns
   - exact output size and sample proof

3. Telemetry reader stress:
   - CLI reader polling at 20 ms to 100 ms intervals
   - GUI polling if in scope
   - playback start/stop while readers are active

4. Renderer matrix stress:
   - all packaged renderer families load and render a fixture or fail with
     expected mismatch

5. Soak test:
   - minimum 2 hours local playback for development proof
   - preferred 8 hours for production-readiness proof
   - telemetry and backend counters sampled continuously

6. CPU pressure:
   - run under normal user workload
   - record CPU, callback durations, drop counters, and telemetry staleness

Acceptance:

- Zero callback deadline misses.
- Zero backend underruns/overruns for production-ready paths.
- Zero file-ring overruns for file smoke/regression paths.
- Zero unexpected provider leaks or stale active-provider reports.
- No sustained CPU growth, memory growth, or thread growth.

## 21. Phase 14 - CoreAudio Production Route Qualification

Goal: prove actual device route behavior when production output is in scope.

Human approval required before opening a real CoreAudio stream.

Preflight steps:

1. Record selected device UID.
2. Record selected device name.
3. Record channel count.
4. Record sample-rate support.
5. Record buffer-size support.
6. Record configured production channel start/count.
7. Record configured monitor channel start/count.
8. Confirm production and monitor ranges do not overlap on the same device.
9. Confirm target output level is safe for speakers and people.

Route test steps:

1. Open/start the approved stream.
2. Send a low-level channel walk.
3. Verify each logical output 0..29 reaches the intended dome speaker 1..30.
4. Verify logical output 30 reaches sub/LFE.
5. Verify channels outside the contract are silent.
6. Verify no system downmix, truncation, duplication, or channel collapse.
7. Verify route remains stable across pause, seek/flush, stop/start, and sample
   rate changes if supported.
8. Save route-test evidence in the audit package.

Acceptance:

- Physical route proof passes for all 31 logical channels.
- Hardware route proof is tied to the exact device, profile, sample rate, and
  output channel range used.

If this phase is not run, the final verdict must say:

```text
Physical Sonic Sphere route compliance: Not Tested.
```

## 22. Phase 15 - Packaging And Distribution Compliance

Goal: prove deployment claims are compatible with the intended VLC baseline.

Steps:

1. Verify current stable desktop target baseline recorded in `AGENTS.md`.
2. Verify package/deployment docs target VLC 3.0.23 unless updated by a newer
   stable desktop release.
3. Verify the local VLC 4.x checkout and `build-v2` are explicitly deprecated
   and not described as the distribution target.
4. Verify plugin ABI compatibility is not assumed across VLC versions.
5. Verify staged package layout includes:
   - matching VLC binary/libs
   - `libvlc2ss_plugin`
   - renderer pack
   - telemetry dump helper
   - Lua extension if included
   - regenerated plugin cache when required
6. Verify install success requires smoke validation and site route validation,
   not file placement alone.

Acceptance:

- Distribution docs cannot lead an installer to copy a mismatched plugin into
  an unrelated VLC app.
- Stable baseline is explicit.

## 23. Phase 16 - Documentation And UI Truth Audit

Goal: make sure docs and UI do not overstate proof.

Steps:

1. Inspect README, PRD, work packages, GUI text, diagnostics bundle, and smoke
   output.
2. Flag wording that says or implies:
   - hardware proven when only null/file backend ran
   - production output proven when only monitor output ran
   - real-time compliant when only a smoke test passed
   - LUFS/true-peak/VU/PPM when only raw peak/RMS exists
   - stable deployment when only local 4.0-dev build was tested
3. Verify GUI status labels distinguish:
   - no provider
   - stale provider
   - active provider
   - dry-run backend
   - stream open
   - physical proof
   - preview/monitor route
   - production route
4. Verify diagnostics bundles include enough facts for external review:
   - active profile path
   - renderer
   - backend
   - device UID/name snapshots
   - route ranges
   - schema version
   - relevant counters
   - proof state

Acceptance:

- Operator-facing surfaces are truthful at a glance.
- Documentation has no hidden proof inflation.

## 24. Phase 17 - Final Compliance Matrix

The final report must include this matrix. Each row must be `Pass`, `Fail`,
`Not Tested`, `Not Applicable`, or `Deferred`.

```text
Area                                      Result        Evidence
----------------------------------------  ------------  ----------------------
Play() has no allocation/free             TBD           TBD
Play() has no blocking locks/waits        TBD           TBD
Play() has no file/network/device I/O     TBD           TBD
Play() work is bounded                    TBD           TBD
Oversized blocks are chunked              TBD           TBD
Start allocates required buffers          TBD           TBD
Stop/Close free only off callback         TBD           TBD
Pause/Flush/Drain lifecycle correct       TBD           TBD
Timing reports valid                      TBD           TBD
Null backend callback-safe                TBD           TBD
File backend callback-safe                TBD           TBD
CoreAudio backend callback-safe           TBD           TBD
CoreAudio route fails closed              TBD           TBD
Physical 31-channel route proven          TBD           TBD
Renderer loader validates before Play     TBD           TBD
Static kernel validates before Play       TBD           TBD
All supported layouts tested              TBD           TBD
Unsupported layouts fail clearly          TBD           TBD
Telemetry callback path bounded           TBD           TBD
Telemetry snapshots coherent              TBD           TBD
Telemetry stale-provider handling         TBD           TBD
GUI/CLI telemetry agreement               TBD           TBD
No standards-backed meter overclaim       TBD           TBD
No hardware proof overclaim               TBD           TBD
Stable VLC baseline respected             TBD           TBD
Long soak/stress passed                   TBD           TBD
Thread/data-race audit passed             TBD           TBD
```

## 25. Final Report Required Shape

The final report must start with the verdict:

```text
Verdict: Fully Compliant | Partially Compliant | Not Compliant | Not Tested
```

Then include:

1. Audited baseline:
   - commit
   - branch
   - dirty-tree status
   - build directory
   - OS and hardware
   - VLC baseline

2. Compliance summary:
   - hard real-time callback
   - lifecycle/timing
   - render/layout correctness
   - backend safety
   - CoreAudio/device proof
   - telemetry/metering truth
   - packaging/deployment truth

3. Findings ordered by severity:
   - finding ID
   - severity
   - affected files/functions
   - evidence
   - compliance impact
   - recommended next action

4. Required retest list:
   - exact checks that must rerun after each fix

5. Human-gated items:
   - CoreAudio real stream tests
   - physical Sonic Sphere route tests
   - any loudness/meter standards tests

6. Claim boundary:
   - what VLC2SS may honestly claim after the audit
   - what VLC2SS may not claim yet

## 26. Audit Exit Criteria

The audit is complete only when:

- Every compliance-matrix row has a result.
- Every `Fail`, `Not Tested`, or `Deferred` row has an explanation.
- Every `Blocker` and `Major` finding has an owner or follow-up work package.
- Runtime measurements are attached for every claimed real-time path.
- Physical route proof is attached or explicitly marked `Not Tested`.
- The final report separates local development proof, CoreAudio stream proof,
  and Sonic Sphere hardware proof.

## 27. Immediate Recommended Audit Order

Run the first audit pass in this order:

1. Worktree and claims inventory.
2. `Play()` call graph.
3. Banned-operation static audit.
4. Allocation/buffer audit.
5. Lock/wait audit.
6. Backend audit for null and file.
7. Telemetry/shared-memory audit.
8. Lifecycle/timing audit.
9. Existing deterministic smoke/regression review.
10. CoreAudio route audit only up to dry-run/probe unless the user approves a
    real stream test.
11. Documentation/UI truth audit.
12. Final compliance matrix.

This order finds hard real-time violations before spending time on broader
runtime and hardware qualification.
