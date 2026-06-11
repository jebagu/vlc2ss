# Codex Work Package: Real-Time-Safe 31-Channel Level Telemetry for VLC `vlc2ss` Audio Output

Version: v2  
Status: implemented locally; automated definition-of-done validation passing
Date: 2026-06-08  
Supersedes: `sonic_sphere_realtime_31ch_telemetry_codex_work_package.md` and `vlc2ss_realtime_31ch_telemetry_codex_work_package.md`  
Target: VLC `vlc2ss` audio output plugin  
Scope: `equal_mono_31` test renderer, real-time-safe 31-channel output path, level telemetry, shared-memory telemetry publisher, CLI telemetry dump  
Out of scope: SwiftUI app, Sonic Sphere hardware/Dante qualification, LUFS/true-peak meter implementation, custom GUI meter ballistics

## Terminology

- `VLC2SS` names this repo's VLC audio-output software.
- `vlc2ss` is the CLI/module/schema/path prefix.
- `vlc2ssgui` names the standalone GUI/monitor app and is out of scope here.
- `Sonic Sphere` means only the physical sphere, hardware, venue, or deployment target.
- `VLC2SS renderer pack` means the in-tree renderer JSON/Markdown/software assets.

## 1. Mission

Build a local, hardware-free verification slice for the VLC `vlc2ss` audio-output plugin.

The slice must prove that VLC decoded PCM can enter the `vlc2ss` audio-output module, pass through the same renderer/backend/timing path used by real VLC2SS renderer pack entries, produce exactly 31 `float32` output channels, and expose deterministic read-only telemetry for automated smoke tests.

The first renderer is intentionally dumb:

```text
renderer id: equal_mono_31
input: any decoded PCM channel count from 1 to VLC2SS_MAX_INPUT_CHANNELS
output: exactly 31 channels
math: average all decoded input channels per frame, then copy that mono value to every output channel 0..30
```

This renderer exists only to verify plumbing, timing, file output, and telemetry. It is not a perceptual renderer and must not be treated as a production VLC2SS renderer.

## 2. Hard constraints

These are non-negotiable.

1. `Play()` must remain real-time safe.
2. `Play()` must not allocate, free, resize buffers, open files, write files, create JSON, print/log, scan directories, touch registry/lease files, perform IPC setup, call UI code, or use blocking locks.
3. `Play()` may only do bounded sample conversion, bounded rendering, bounded level-stat calculation, bounded queue/ring writes, VLC block release, and timing accounting.
4. All buffers used by `Play()` must be allocated in `Start()` or earlier.
5. If a VLC input block is larger than the configured scratch capacity, split it into bounded chunks. Do not `realloc`.
6. The file-output backend must not call `fwrite`, `write`, `fsync`, `fprintf`, or equivalent from `Play()`.
7. The shared-memory publisher must not run on the audio callback path.
8. The telemetry reader/CLI must never depend on Sonic Sphere hardware.
9. This package must not invent LUFS, true-peak, VU, PPM, decay, hold, or GUI meter ballistics.
10. This package may expose raw sample peak/RMS telemetry only.
11. Any future loudness or true-peak meter must use VLC's meter API and/or a proven library such as `libebur128`; do not implement a custom loudness standard.
12. `equal_mono_31` must use the same input conversion, output buffer, backend, timing, and telemetry path as real renderers. It may bypass renderer JSON and geometry lookup internally, but it must not bypass the pipeline being tested.

## 3. References Codex must inspect before coding

Primary VLC references:

- `include/vlc_aout.h`
- `modules/audio_output/amem.c`
- `modules/audio_output/adummy.c`
- `modules/audio_output/meson.build`

Important implementation lessons:

- `vlc_aout.h` defines the audio-output lifecycle: `start`, `stop`, `play`, `pause`, `flush`, `drain`, volume/mute hooks, and timing/drained reports.
- `amem.c` is structurally useful for receiving decoded samples and forwarding them to an external consumer, but do not copy its `Play()` locking pattern into this plugin. This plugin's `Play()` must be lock-free.
- `adummy.c` is structurally useful for minimal timing/report behavior.
- VLC already exposes an audio meter API with loudness fields and plugin support. Do not create a separate loudness standard in this package.

External references:

- PortAudio callback guidance for real-time callback restrictions.
- `libebur128` for future EBU R128/BS.1770-style loudness and true-peak support.
- Orbisonic renderer tree from `https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers` for the surrounding VLC2SS renderer pack, though this package only adds the built-in test renderer.

## 4. Product behavior

### 4.1 Normal smoke path

The developer runs VLC with:

```sh
vlc --aout=vlc2ss \
    --vlc2ss-renderer=equal_mono_31 \
    --vlc2ss-output=file \
    --vlc2ss-output-file=/tmp/vlc2ss_equal_mono_31.f32 \
    path/to/test_fixture.wav
```

Expected behavior:

1. VLC decodes the input to PCM.
2. `vlc2ss` starts with a decoded input format and requests/normalizes to interleaved `FL32` where possible.
3. The plugin selects the built-in `equal_mono_31` renderer.
4. `Play()` converts each block into the internal interleaved `float32` path if required.
5. `equal_mono_31` computes one mono value per frame by averaging all decoded input channels.
6. The renderer writes the same value to all 31 output channels.
7. The output is pushed to a preallocated audio/file backend ring.
8. A writer thread drains the file ring to disk.
9. The audio path updates bounded per-block level stats and pushes them into a preallocated stats queue.
10. A publisher thread aggregates stats and publishes coherent shared-memory telemetry snapshots.
11. `vlc2ss-telemetry-dump` can read the active provider and print text or JSON.
12. VLC timing reports continue to obey start, pause, flush, drain, and stop semantics.

### 4.2 Telemetry output

The CLI supports:

```sh
vlc2ss-telemetry-dump
vlc2ss-telemetry-dump --json
vlc2ss-telemetry-dump --provider <provider-id-or-shm-name>
vlc2ss-telemetry-dump --once
vlc2ss-telemetry-dump --watch --interval-ms 100
```

Human output must include:

- provider status: `no_provider`, `stale`, `active`, `invalid`
- provider id
- writer PID
- schema version
- renderer id
- backend name
- backend state
- sample rate
- input channel count
- output channel count
- input layout/mask if known
- stream generation
- rendered frame count
- timing report count
- underrun/overrun/drop counters
- input level stats
- exactly 31 output channel level stats

JSON output must be deterministic and stable enough for smoke tests. The plugin/publisher must not format JSON. JSON is a CLI-only responsibility.

## 5. Terminology

Use these names consistently:

- `level telemetry`: raw sample peak/RMS/count data suitable for smoke tests and simple bars.
- `meter`: reserved for a future standards-backed meter implementation.
- `sample_peak_linear`: maximum absolute sample value in the publication window.
- `rms_linear`: square root of average sample square in the publication window.
- `clip_count`: number of samples where `fabsf(sample) > 1.0f`.
- `nonfinite_count`: count of NaN or Inf samples observed.
- `publication_window`: the aggregation window used by the publisher thread, not the audio callback block size.

Do not call this package's raw peak/RMS output LUFS, loudness, VU, PPM, dBTP, or true peak.

## 6. Constants and limits

Add explicit constants. Use project naming conventions if the existing plugin already has equivalents.

```c
#define VLC2SS_OUTPUT_CHANNELS 31
#define VLC2SS_MAX_INPUT_CHANNELS 32
#define VLC2SS_DEFAULT_MAX_BLOCK_FRAMES 8192
#define VLC2SS_LEVEL_QUEUE_CAPACITY 256
#define VLC2SS_FILE_RING_FRAMES_DEFAULT 262144
#define VLC2SS_TELEMETRY_SCHEMA_VERSION 1
#define VLC2SS_TELEMETRY_RENDERER_ID_MAX 64
#define VLC2SS_TELEMETRY_BACKEND_NAME_MAX 32
#define VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX 128
```

Rules:

1. `VLC2SS_OUTPUT_CHANNELS` is exactly 31.
2. Inputs above `VLC2SS_MAX_INPUT_CHANNELS` must fail start or explicitly downselect by a documented policy. For this slice, prefer fail start.
3. `VLC2SS_DEFAULT_MAX_BLOCK_FRAMES` must be configurable only outside the audio callback.
4. All array sizes in telemetry structs must be fixed at compile time.
5. No variable-length strings in shared memory.

## 7. Renderer implementation

### 7.1 Add built-in renderer `equal_mono_31`

Add a renderer implementation behind the same renderer interface used by real VLC2SS renderer wrappers.

Required interface shape, adapted to the existing codebase:

```c
typedef struct vlc2ss_renderer vlc2ss_renderer_t;

typedef struct vlc2ss_render_context {
    uint32_t sample_rate;
    uint32_t input_channels;
    uint32_t output_channels;
    uint64_t stream_generation;
} vlc2ss_render_context_t;

typedef int (*vlc2ss_renderer_render_fn)(
    vlc2ss_renderer_t *renderer,
    const float *input_interleaved,
    uint32_t input_channels,
    float *output_interleaved,
    uint32_t output_channels,
    uint32_t frames);
```

`equal_mono_31` behavior:

```text
for each frame f:
    double sum = 0.0
    for each input channel c:
        sum += input[f * input_channels + c]
    float mono = (float)(sum / input_channels)
    for output channel o in 0..30:
        output[f * 31 + o] = mono
```

Rules:

1. Include every decoded input channel in the average, including LFE if present.
2. Treat output channel 30 exactly like channels 0..29 in this renderer.
3. Do not apply gain compensation, limiting, clipping, bass routing, geometry, or renderer JSON.
4. Do not special-case stereo, 5.1, or 7.1. The same formula must apply.
5. Use `double` for the sum and cast once to `float`.
6. Do not modify input buffers in place.
7. The output samples for all 31 channels in a frame must be bit-identical.

### 7.2 Renderer selection

Add or update renderer selection so this works:

```sh
--vlc2ss-renderer=equal_mono_31
```

Rules:

1. If `equal_mono_31` is selected, instantiate the built-in test renderer.
2. Other renderer paths must remain unchanged.
3. Missing or invalid renderer IDs must fail loudly with a clear error.
4. Do not silently fall back to `equal_mono_31` unless the user explicitly selected it.

## 8. Real-time-safe processing path

### 8.1 `Start()` responsibilities

`Start()` may allocate and initialize everything needed by the stream:

- renderer instance
- format conversion state
- input scratch buffers
- output scratch buffers
- file/audio backend ring buffer
- file writer thread
- telemetry stats SPSC queue
- telemetry publisher thread
- shared-memory region
- provider registry/lease record
- timing state
- counters

`Start()` must validate:

- input format is decoded PCM, not compressed pass-through
- sample rate is sane
- input channel count is `1..VLC2SS_MAX_INPUT_CHANNELS`
- renderer output channel count is exactly 31 for this slice
- all rings and scratch buffers are allocated
- backend can start before `Play()` is accepted

### 8.2 `Play()` allowed operations

`Play()` may do only:

1. Read current immutable stream state.
2. Convert the VLC block to interleaved `float32` using preallocated scratch if needed.
3. Split the VLC block into chunks no larger than `max_block_frames`.
4. Render each chunk into preallocated 31-channel output scratch.
5. Compute per-block raw level stats from input and output samples.
6. Push rendered output into a preallocated SPSC backend ring.
7. Push a compact level-stat record into a preallocated SPSC telemetry queue.
8. Increment atomic or audio-thread-owned counters.
9. Release the VLC `block_t` exactly once.
10. Perform bounded timing accounting and call `aout_TimingReport()` only when valid.

### 8.3 `Play()` banned operations

`Play()` must not do any of the following:

- `malloc`, `calloc`, `realloc`, `free`, `new`, `delete`
- file I/O
- network I/O
- shared-memory creation, mapping, unlinking, or registry updates
- JSON formatting or parsing
- directory scans
- renderer JSON loading
- logging, `printf`, `fprintf`, `msg_*`, `assert` that may abort production playback
- blocking mutex locks
- condition variable waits
- thread creation or joining
- dynamic module/plugin loading
- UI calls
- blocking IPC
- unbounded loops dependent on external state

### 8.4 Handling oversized blocks

If `block->i_nb_samples > max_block_frames`, process it in chunks:

```text
offset = 0
while offset < block_frames:
    chunk_frames = min(max_block_frames, block_frames - offset)
    process chunk using preallocated scratch
    offset += chunk_frames
```

Do not allocate a larger buffer. Do not fail playback solely because a block is larger than scratch capacity.

## 9. Output backend design

### 9.1 Backend interface

Add or adapt a backend interface like:

```c
typedef struct vlc2ss_backend vlc2ss_backend_t;

typedef struct vlc2ss_backend_clock {
    bool valid;
    uint64_t rendered_frames;
    uint64_t queued_frames;
    vlc_tick_t system_time_for_next_frame;
    vlc_tick_t estimated_latency;
    const char *clock_source; /* fixed string or enum converted off RT path */
} vlc2ss_backend_clock_t;

int vlc2ss_backend_start(vlc2ss_backend_t *b, const vlc2ss_backend_config_t *cfg);
void vlc2ss_backend_stop(vlc2ss_backend_t *b);
int vlc2ss_backend_push_rt(vlc2ss_backend_t *b, const float *interleaved_31, uint32_t frames);
void vlc2ss_backend_pause(vlc2ss_backend_t *b, bool pause);
void vlc2ss_backend_flush(vlc2ss_backend_t *b);
void vlc2ss_backend_drain(vlc2ss_backend_t *b);
bool vlc2ss_backend_get_clock_rt(vlc2ss_backend_t *b, vlc2ss_backend_clock_t *out);
```

`vlc2ss_backend_push_rt()` must be real-time safe. It may push to a lock-free preallocated ring and return an overrun/drop error code. It must not block.

### 9.2 File backend

The file backend exists for smoke testing. It must have two modes:

1. `file_rt`: real-time-safe file backend using a preallocated SPSC ring and writer thread.
2. `file_offline_non_rt`: optional simpler backend for isolated offline tests only. Do not use this in real-time acceptance tests.

Default for `--vlc2ss-output=file` must be `file_rt`.

`file_rt` rules:

1. `Play()` writes rendered frames only into a preallocated ring.
2. A writer thread drains the ring and performs all disk I/O.
3. If the ring is full, drop or reject the chunk according to a documented policy and increment `file_ring_overrun_count`.
4. Smoke tests must fail if `file_ring_overrun_count != 0`.
5. The writer thread may allocate only during `Start()` or before playback begins.
6. On `Stop()`, flush and join the writer thread outside `Play()`.
7. The output file format for this package is raw interleaved little-endian `float32`, 31 channels.

### 9.3 Null backend

Add or maintain a null backend for deterministic timing and telemetry tests without writing audio.

Rules:

1. Null backend accepts rendered frames and discards them.
2. It updates counters and synthetic clock state.
3. It must be fully real-time safe.

## 10. Timing model

Implement explicit timing state. Do not leave timing implicit.

Required state:

```c
typedef struct vlc2ss_timing_state {
    uint64_t stream_generation;
    bool started;
    bool paused;
    bool draining;
    bool after_flush_waiting_for_first_play;
    bool have_first_play_date;
    vlc_tick_t first_play_system_date;
    vlc_tick_t first_play_audio_pts;
    uint64_t rendered_frames_since_generation_start;
    uint64_t timing_report_count;
    uint64_t drained_report_count;
    uint64_t flush_count;
    uint64_t pause_count;
    uint64_t underrun_count;
    uint64_t overrun_count;
} vlc2ss_timing_state_t;
```

Rules:

1. Increment `stream_generation` on successful `Start()`.
2. Increment `stream_generation` on `Flush()`.
3. After `Start()` or `Flush()`, do not report timing until the next `Play()`.
4. On first `Play()` after `Start()` or `Flush()`, set `first_play_system_date = date` and `first_play_audio_pts = block->i_pts` if valid, otherwise use zero-based audio timestamp policy and document it.
5. Report the first timing point as soon as valid backend clock data exists.
6. Continue reporting timing periodically while playing.
7. Do not call `aout_TimingReport()` while paused, after drain, after stop, or after flush before the next play.
8. On `Drain()`, ask backend to drain asynchronously if supported and call `aout_DrainedReport()` when drained.
9. On `Flush()`, clear backend rings, clear pending file output, clear telemetry window state, and mark `after_flush_waiting_for_first_play = true`.
10. On `Pause(true)`, stop reporting timing and pause backend as quickly as possible.
11. On `Pause(false)`, resume backend and timing only after the backend is ready.
12. For null/file smoke backends, mark clock source as `synthetic` in telemetry.

## 11. Level telemetry design

### 11.1 Scope

This package implements raw level telemetry, not a standards-compliant audio meter.

For each input channel up to `VLC2SS_MAX_INPUT_CHANNELS` and each of the 31 output channels, publish:

```c
typedef struct vlc2ss_level_channel_snapshot {
    float sample_peak_linear;
    float rms_linear;
    uint64_t sample_count;
    uint64_t clip_count;
    uint64_t nonfinite_count;
} vlc2ss_level_channel_snapshot_t;
```

Publication windows must be fixed and documented, for example `100 ms` or `250 ms`. Prefer `100 ms` for responsive CLI/UI smoke monitoring.

### 11.2 Per-block stats record

`Play()` computes a compact per-block record and pushes it into a preallocated SPSC queue:

```c
typedef struct vlc2ss_level_block_stats {
    uint64_t stream_generation;
    uint64_t first_frame_index;
    uint32_t frames;
    uint32_t input_channels;
    uint32_t output_channels;
    float input_peak[VLC2SS_MAX_INPUT_CHANNELS];
    double input_sumsq[VLC2SS_MAX_INPUT_CHANNELS];
    uint64_t input_clip_count[VLC2SS_MAX_INPUT_CHANNELS];
    uint64_t input_nonfinite_count[VLC2SS_MAX_INPUT_CHANNELS];
    float output_peak[VLC2SS_OUTPUT_CHANNELS];
    double output_sumsq[VLC2SS_OUTPUT_CHANNELS];
    uint64_t output_clip_count[VLC2SS_OUTPUT_CHANNELS];
    uint64_t output_nonfinite_count[VLC2SS_OUTPUT_CHANNELS];
} vlc2ss_level_block_stats_t;
```

Rules:

1. The struct must be fixed-size.
2. The queue must be preallocated.
3. If the queue is full, drop the stats record and increment `level_stats_drop_count`.
4. Audio must continue if level telemetry drops.
5. Publisher thread consumes stats and computes windowed RMS.
6. Publisher thread resets window accumulators at each publication boundary.
7. The audio thread must not expose partially written accumulators to the publisher.
8. There must be no C/C++ data race between `Play()` and publisher/reader threads.

### 11.3 Math

For a publication window:

```text
sample_peak_linear = max(abs(sample))
rms_linear = sqrt(sum(sample * sample) / sample_count)
clip_count = count(abs(sample) > 1.0)
nonfinite_count = count(!isfinite(sample))
```

Rules:

1. Publish linear values.
2. CLI may derive dBFS using `20.0 * log10(value)`, with zero displayed as `-inf`.
3. Do not apply smoothing, decay, peak hold, K-weighting, oversampling, or loudness gating.
4. Do not clamp samples for telemetry.
5. Do not modify audio based on telemetry.

### 11.4 Future standards-backed meters

Do not implement these in this package:

- LUFS momentary/short-term/integrated
- loudness range
- dBTP/true peak
- VU/PPM ballistics
- GUI meter decay/hold

Future work may add:

1. VLC audio meter API integration.
2. `libebur128` integration for standards-backed loudness and true-peak where the channel layout is meaningful.
3. A deliberate policy for 30.1 loudness, because conventional broadcast loudness assumptions do not automatically map to a custom 30.1 sphere.

## 12. Shared-memory telemetry contract

### 12.1 Ownership

Publisher thread owns:

- POSIX shared-memory creation and cleanup
- provider registry/lease file creation and updates
- heartbeat updates
- snapshot aggregation
- snapshot publication
- human-readable error strings

Audio thread owns:

- audio rendering
- backend push
- per-block level stats creation
- real-time-safe queue/ring writes
- audio-thread-local counters

CLI reader owns:

- registry discovery
- shared-memory opening/mapping
- coherence validation
- JSON/human formatting

### 12.2 Provider discovery

Use a registry/lease file. Location:

1. Linux: `$XDG_RUNTIME_DIR/vlc2ss/vlc-providers/`
2. macOS: user runtime or temp directory, for example `$TMPDIR/vlc2ss/vlc-providers/`
3. Permissions: user-only, equivalent to `0600` for files and `0700` for directories.

Registry record must include:

- provider UUID, generated at provider start
- writer PID
- process start timestamp or monotonic birth token if available
- shared-memory object name
- schema version
- last heartbeat timestamp
- renderer id
- backend name

Rules:

1. Do not trust PID alone because PIDs can be reused.
2. A provider is stale if the heartbeat age exceeds the configured stale threshold, default `2 seconds`.
3. Reader must handle no provider, multiple providers, stale provider, invalid schema, and permission errors.
4. Registry updates are publisher-thread-only.

### 12.3 Snapshot coherence

Use double-buffered snapshots with release/acquire atomics.

Shared memory top-level shape:

```c
typedef struct vlc2ss_telemetry_header {
    uint32_t magic;
    uint16_t schema_version;
    uint16_t header_size;
    uint32_t snapshot_size;
    uint32_t slot_count;
    _Atomic uint32_t active_slot;
    _Atomic uint64_t commit_sequence;
    uint8_t provider_uuid[16];
    uint32_t writer_pid;
    uint64_t provider_instance_id;
} vlc2ss_telemetry_header_t;

typedef struct vlc2ss_telemetry_shared {
    vlc2ss_telemetry_header_t header;
    vlc2ss_telemetry_snapshot_t slots[2];
} vlc2ss_telemetry_shared_t;
```

Writer algorithm:

```text
1. Choose inactive slot.
2. Fill entire snapshot slot.
3. Store snapshot sequence in the slot.
4. Release-store active_slot.
5. Release-store commit_sequence last.
```

Reader algorithm:

```text
1. Acquire-load commit_sequence A.
2. Acquire-load active_slot.
3. Validate active_slot < 2.
4. Copy the selected snapshot locally.
5. Acquire-load commit_sequence B.
6. Accept only if A == B, schema matches, sizes match, magic matches, slot sequence matches, and heartbeat is fresh.
```

Rules:

1. No variable-length payloads.
2. All strings are fixed-size UTF-8 or ASCII buffers with guaranteed NUL termination.
3. Reader must reject torn, stale, mismatched, or future-schema snapshots unless explicitly run with a compatibility/debug flag.
4. Snapshot struct size must be tested.

### 12.4 Snapshot contents

Minimum snapshot fields:

```c
typedef struct vlc2ss_telemetry_snapshot {
    uint64_t snapshot_sequence;
    uint64_t heartbeat_sequence;
    uint64_t publish_time_monotonic_ns;
    uint64_t stream_generation;

    uint32_t sample_rate;
    uint32_t input_channels;
    uint32_t output_channels;
    uint32_t input_physical_channel_mask;

    char renderer_id[VLC2SS_TELEMETRY_RENDERER_ID_MAX];
    char backend_name[VLC2SS_TELEMETRY_BACKEND_NAME_MAX];
    uint32_t backend_state;
    uint32_t last_error_code;
    char last_error_message[VLC2SS_TELEMETRY_ERROR_MESSAGE_MAX];

    uint64_t rendered_frames;
    uint64_t backend_queued_frames;
    uint64_t backend_dropped_frames;
    uint64_t file_ring_overrun_count;
    uint64_t level_stats_drop_count;
    uint64_t timing_report_count;
    uint64_t drained_report_count;
    uint64_t flush_count;
    uint64_t pause_count;
    uint64_t non_rt_violation_count;

    vlc2ss_level_channel_snapshot_t input_levels[VLC2SS_MAX_INPUT_CHANNELS];
    vlc2ss_level_channel_snapshot_t output_levels[VLC2SS_OUTPUT_CHANNELS];
} vlc2ss_telemetry_snapshot_t;
```

`non_rt_violation_count` may be zero for now if instrumentation is not available, but the field should exist so tests and future instrumentation have a stable home.

## 13. CLI monitor

Add a local tool named one of:

- `vlc2ss-telemetry-dump`
- `vlc-vlc2ss-telemetry-dump`

Prefer `vlc2ss-telemetry-dump` unless the repo naming conventions suggest otherwise.

### 13.1 CLI behavior

Required modes:

```sh
vlc2ss-telemetry-dump --once
vlc2ss-telemetry-dump --json --once
vlc2ss-telemetry-dump --watch --interval-ms 100
vlc2ss-telemetry-dump --provider <id-or-shm-name> --json --once
```

Exit codes:

```text
0 active provider read successfully
1 no provider
2 stale provider
3 invalid/torn snapshot
4 schema mismatch
5 permission/open/mapping error
64 bad CLI arguments
```

JSON requirements:

1. Stable key order if practical.
2. No nondeterministic formatting beyond timestamps/counters.
3. Include all 31 output levels.
4. Include `status` as one of `no_provider`, `stale`, `invalid`, `active`.
5. Include `renderer_id`, `backend_name`, `input_channels`, `output_channels`, `rendered_frames`, `stream_generation`, and counters needed by smoke tests.

### 13.2 No UI in this package

Do not implement the SwiftUI monitor app in this package.

The CLI and shared reader library are the contract. The SwiftUI monitor will reuse the same reader in a later package.

## 14. Integration points and proposed files

Adapt names to the current project layout, but keep these responsibilities separate.

```text
modules/audio_output/vlc2ss.c
modules/audio_output/vlc2ss/
  vlc2ss_renderer_builtin_equal_mono_31.h
  vlc2ss_renderer_builtin_equal_mono_31.c
  vlc2ss_realtime.h
  vlc2ss_spsc_ring.h
  vlc2ss_spsc_ring.c
  vlc2ss_backend.h
  vlc2ss_backend_file.h
  vlc2ss_backend_file.c
  vlc2ss_backend_null.h
  vlc2ss_backend_null.c
  vlc2ss_level_telemetry.h
  vlc2ss_level_telemetry.c
  vlc2ss_telemetry_schema.h
  vlc2ss_telemetry_publisher.h
  vlc2ss_telemetry_publisher.c
  vlc2ss_telemetry_reader.h
  vlc2ss_telemetry_reader.c
  vlc2ss_provider_registry.h
  vlc2ss_provider_registry.c
  vlc2ss_timing.h
  vlc2ss_timing.c
  vlc2ss_pcm.h
  vlc2ss_pcm.c
  vlc2ss_test_hooks.h
  vlc2ss_test_hooks.c
bin/
  vlc2ss-telemetry-dump.c
tests/vlc2ss/
  test_equal_mono_31.c
  test_level_telemetry.c
  test_spsc_ring.c
  test_telemetry_schema.c
  test_telemetry_reader.c
  test_backend_file_rt.c
  test_timing_state.c
  smoke_equal_mono_31.sh
```

Do not merge all logic into `vlc2ss.c`. Keep the VLC module thin.

## 15. Test plan

### 15.1 Unit tests

Required tests:

1. `equal_mono_31` accepts mono, stereo, and 5.1 buffers.
2. `equal_mono_31` writes exactly 31 output channels.
3. For every rendered frame, output channels 0..30 are bit-identical.
4. Mono average includes every input channel, including LFE-positioned channels when present.
5. Input buffers are not modified.
6. Oversized VLC-style blocks are split into chunks without allocation.
7. Level stats peak/RMS/clip/nonfinite math is finite and correct.
8. Zero input produces zero peak, zero RMS, zero clips, zero nonfinite.
9. NaN/Inf input increments nonfinite count and does not poison published RMS.
10. SPSC ring handles full/empty/wraparound correctly.
11. File backend ring overrun increments the correct counter.
12. Telemetry structs have fixed expected sizes.
13. Telemetry reader rejects bad magic.
14. Telemetry reader rejects schema mismatch.
15. Telemetry reader rejects torn snapshot sequence.
16. Telemetry reader rejects stale heartbeat.
17. Timing state forbids reports after flush until the next play.
18. Timing state forbids reports while paused.
19. Drain calls drained report exactly once per drain completion.

### 15.2 Real-time guard tests

Add test hooks or compile-time instrumentation where practical:

1. `audio_thread_alloc_count == 0` during `Play()` smoke path.
2. `audio_thread_file_io_count == 0` during `Play()` smoke path.
3. `audio_thread_log_count == 0` during `Play()` smoke path.
4. `audio_thread_lock_count == 0` for blocking locks during `Play()` smoke path.

If direct instrumentation is too invasive for the first patch, add wrapper macros and TODOs, but acceptance must still review the `Play()` path manually for banned calls.

### 15.3 Runtime smoke test

Add or update smoke script:

```sh
smoke_equal_mono_31.sh
```

The smoke must:

1. Generate or locate a deterministic one-second stereo `float32` or WAV fixture.
2. Launch VLC with `--aout=vlc2ss --vlc2ss-renderer=equal_mono_31 --vlc2ss-output=file`.
3. Run `vlc2ss-telemetry-dump --json --once` during active playback.
4. Assert provider status is `active`.
5. Assert renderer is `equal_mono_31`.
6. Assert output channel count is `31`.
7. Assert input channel count is expected for the fixture.
8. Assert `rendered_frames > 0` while active.
9. Assert `timing_report_count > 0` if enough playback duration has elapsed for timing reports.
10. Assert `file_ring_overrun_count == 0`.
11. Assert `level_stats_drop_count == 0`.
12. Wait for playback exit.
13. Assert provider becomes stale or disappears.
14. Validate rendered raw file size as `telemetry.rendered_frames * 31 * sizeof(float)`, allowing a final-frame synchronization method documented by the test.
15. Read the raw rendered file and assert every frame has 31 bit-identical samples.
16. Assert each frame's output value equals the arithmetic average of the decoded input channels, within exact fixture expectations.

Do not assert raw file size as `sample_rate * seconds * 31 * sizeof(float)` unless the test also proves exact decoded frame count. Prefer telemetry frame count plus fixture frame count.

### 15.4 Fault tests

Add tests or manual scripts for:

1. Kill publisher mid-publication and verify reader reports invalid or stale, not success.
2. Fill telemetry stats queue and verify audio continues while `level_stats_drop_count` increments.
3. Fill file ring and verify audio continues while `file_ring_overrun_count` increments, then fail smoke acceptance if this occurs in normal conditions.
4. Seek during playback and verify `stream_generation` increments after flush and no stale pre-seek audio appears in file output after the flush boundary.
5. Pause/resume and verify no timing reports are emitted while paused.

## 16. Acceptance criteria

The package is complete only when all of these are true:

1. VLC builds with the `vlc2ss` audio-output module and the new telemetry CLI.
2. `vlc --aout=vlc2ss --vlc2ss-renderer=equal_mono_31 --vlc2ss-output=file` produces a raw interleaved `float32` 31-channel file.
3. For the deterministic fixture, every output frame contains 31 bit-identical samples.
4. For the deterministic fixture, the output sample equals the average of all decoded input channels for that frame.
5. `Play()` contains no allocation, file I/O, JSON, registry access, logging, UI calls, thread creation, thread join, dynamic loading, or blocking locks.
6. The file backend performs disk I/O only on the writer thread.
7. Shared-memory creation and provider registry updates occur only on the publisher/control path, never in `Play()`.
8. Level telemetry is published through coherent fixed-size snapshots.
9. `vlc2ss-telemetry-dump --json --once` can assert renderer id, backend, input channel count, output channel count, counters, and all 31 output level values.
10. Telemetry reader rejects stale, torn, bad-magic, and schema-mismatched snapshots.
11. Smoke tests show `file_ring_overrun_count == 0` and `level_stats_drop_count == 0` in normal conditions.
12. Timing reports obey start, pause, flush, drain, and stop semantics.
13. The implementation does not add custom LUFS, true-peak, VU, PPM, or GUI meter logic.
14. Documentation clearly states that this is level telemetry, not production metering.

## 17. Implementation sequence for Codex

Work in this order.

### Step 1: Add constants and schema headers

Create `vlc2ss_telemetry_schema.h`, `vlc2ss_level_telemetry.h`, and `vlc2ss_realtime.h` with constants, fixed structs, and compile-time static asserts.

Acceptance for this step:

- Code compiles.
- Struct sizes are fixed and tested.
- No implementation logic yet.

### Step 2: Add `equal_mono_31`

Implement built-in renderer behind the existing renderer interface.

Acceptance for this step:

- Unit tests pass for mono, stereo, 5.1.
- Output is exactly 31 channels.
- Per-frame outputs are bit-identical.

### Step 3: Add SPSC ring utilities

Implement a simple bounded single-producer/single-consumer ring for fixed-size elements and/or float frame blocks.

Acceptance for this step:

- No allocation after initialization.
- Full/empty/wraparound tests pass.
- Push operation is nonblocking.

### Step 4: Add real-time-safe file backend

Implement `file_rt` backend using a preallocated ring and writer thread.

Acceptance for this step:

- `Play()` path calls only `vlc2ss_backend_push_rt()`.
- Writer thread owns all disk I/O.
- Overrun counter works.
- Backend stop joins writer thread outside `Play()`.

### Step 5: Add level stats queue and aggregator

Compute per-block stats in `Play()` and aggregate in publisher thread.

Acceptance for this step:

- Stats math tests pass.
- Queue drop counter works.
- No shared mutable accumulator is read/written by both audio and publisher threads without a queue or atomics.

### Step 6: Add shared-memory publisher and provider registry

Implement fixed-size double-buffered snapshot publication and registry/lease discovery.

Acceptance for this step:

- Reader can open active provider.
- Reader rejects stale/torn/bad schema.
- Registry files are user-only.
- Publisher cleanup removes or invalidates provider records.

### Step 7: Add CLI telemetry dump

Implement text and JSON output.

Acceptance for this step:

- CLI works without VLC hardware.
- JSON has deterministic fields for smoke tests.
- Exit codes follow this package.

### Step 8: Wire into VLC `vlc2ss` module

Wire renderer, backend, timing, and telemetry into `Start()`, `Play()`, `Pause()`, `Flush()`, `Drain()`, and `Stop()`.

Acceptance for this step:

- Existing renderer/kernel paths still compile.
- `equal_mono_31` works through the same backend and telemetry path.
- `Play()` passes real-time review.

### Step 9: Add runtime smoke test

Add end-to-end test with deterministic fixture, file output, telemetry dump, and raw file validation.

Acceptance for this step:

- Smoke passes locally.
- Normal smoke has zero file-ring overruns and zero level-stats drops.
- Provider becomes stale or disappears after playback exit.

## 18. Things Codex must not do

1. Do not implement the SwiftUI app.
2. Do not invent a custom loudness meter.
3. Do not call raw peak/RMS telemetry “LUFS” or “true peak.”
4. Do not write files from `Play()`.
5. Do not publish shared-memory snapshots from `Play()`.
6. Do not parse renderer JSON from `Play()`.
7. Do not use blocking locks from `Play()`.
8. Do not use `amem.c` as permission to lock inside `Play()`.
9. Do not silently fall back to `equal_mono_31`.
10. Do not validate the file output only by wall-clock duration.
11. Do not add Sonic Sphere hardware control in this package.

## 19. Documentation updates

Add or update developer docs with:

1. How to run VLC with `equal_mono_31`.
2. How to use `vlc2ss-telemetry-dump`.
3. Telemetry schema version and stability expectations.
4. Explanation that this package exposes level telemetry, not production metering.
5. Real-time restrictions for future plugin contributors.
6. Explanation of file backend modes: `file_rt` vs `file_offline_non_rt` if both exist.
7. Known limitation: hardware/Dante acceptance is not covered by this package.

## 20. Definition of done

A reviewer should be able to run one command or script and see:

1. VLC plays a deterministic fixture through `vlc2ss`.
2. The selected renderer is `equal_mono_31`.
3. A raw 31-channel `float32` file is created.
4. Every rendered frame has 31 equal samples.
5. Telemetry shows an active provider during playback.
6. Telemetry exposes all 31 output channel level snapshots.
7. Telemetry frame/commit sequences advance coherently.
8. Timing report counters advance while playing and not while paused/flushed/stopped.
9. Provider becomes stale or disappears after VLC exits.
10. No file-ring overrun or level-stats drop occurs under normal smoke-test conditions.
11. The `Play()` path passes real-time review.

## 21. Reviewer checklist

Before approving, inspect `Play()` and all functions reachable from it. Reject the patch if any reachable code performs:

- allocation/free
- file or network I/O
- logging/printing
- JSON formatting/parsing
- registry or shared-memory setup
- blocking locks or waits
- thread create/join
- dynamic renderer loading
- UI calls
- unbounded retry loops

Also reject the patch if:

- `equal_mono_31` bypasses the real backend or telemetry path
- output channel count is not exactly 31
- telemetry uses variable-length payloads
- reader accepts torn/stale snapshots
- smoke tests only check wall-clock duration
- custom loudness/true-peak/VU/PPM logic appears in this package

## 22. Local closure record

Closed locally on 2026-06-08 against the deprecated VLC 4 `build-v2` harness
and `build-tests-v2` directories. This closure is historical regression proof
only; it is not stable VLC 3.0.23 install, packaging, or distribution proof.

Validation gates:

1. `meson setup --reconfigure build-tests-v2`
2. Deprecated VLC 4 harness-only: `meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play`
3. `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs`
4. `bash modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh`
5. `git diff --check`

Automated smoke coverage now verifies the deterministic `equal_mono_31`
renderer, 31-channel raw `FL32` output, active telemetry during playback,
coherent sequence advancement, nonzero timing reports, zero normal-path file
ring overruns, zero normal-path level-stat drops, and stale or missing provider
state after playback exit.

Manual real-time review inspected `Play()` and the functions it reaches for the
normal renderer/file/telemetry path. Disk I/O is isolated to the file writer
thread, provider registry and shared-memory setup are isolated to publisher
startup/cleanup, telemetry JSON is CLI-only, and `Play()` is limited to bounded
conversion, rendering, stats calculation, nonblocking queue/ring pushes,
counter/timing updates, and VLC block release.

Hardware and Dante qualification remain explicitly out of scope for this work
package.
