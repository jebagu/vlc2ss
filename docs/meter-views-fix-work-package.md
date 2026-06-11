# Work Package: Fix VLC2SS Meter Views And Meter Source

## 1. Objective

Fix or rewrite the current meter views and the supporting meter backend/bridge code so that VLC2SS meters are realtime-safe, peak-safe, correctly named, calibrated, and visually driven by a replaceable style layer.

This package is implementation work for a later slice. Do not copy code or visual assets from `STYLE_REFERENCE_GITHUB_URL` until the actual URL and license have been inspected.

## 2. Files To Modify

Backend and bridge:

- `modules/audio_output/vlc2ss.c`
- `modules/audio_output/vlc2ss/vlc2ss_level_telemetry.c`
- `modules/audio_output/vlc2ss/vlc2ss_level_telemetry.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_schema.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSTelemetryBridge/include/VLC2SSTelemetryBridge.h`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSTelemetryBridge/VLC2SSTelemetryBridge.c`

Suggested new backend files:

- `modules/audio_output/vlc2ss/vlc2ss_meter_source.h`
- `modules/audio_output/vlc2ss/vlc2ss_meter_source.c`

Swift model and UI:

- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetrySnapshot.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetryReader.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/VUMeterDataModel.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/ActiveProfile.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/MainTabView.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/DesignSystem.swift`

Suggested new Swift files:

- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/MeterVisualModel.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/MeterViews.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/MeterStyle.swift`

Tests:

- `test/modules/audio_output/vlc2ss.c`
- `extras/vlc2ss/vlc2ssgui/Tests/VLC2SSGUICoreTests/VUMeterDataModelTests.swift`
- New: `extras/vlc2ss/vlc2ssgui/Tests/VLC2SSGUICoreTests/MeterVisualModelTests.swift`

Docs:

- `extras/vlc2ss/vlc2ssgui/README.md`
- `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md` only if schema semantics change and the active work package needs a closure note.

## 3. Proposed Target Architecture

Audio/backend plane:

- VLC audio-output `Play()` measures audio only.
- It does not call GUI, Swift, repaint, message-thread APIs, logging, allocation, or locks.
- It also does not open files, write files, create JSON, scan directories, touch provider registry/lease files, set up IPC, wait on control channels, or perform blocking IPC.
- It updates a processor/backend-owned `vlc2ss_meter_source_t`.
- Measurement uses linear amplitude/power.
- Peak capture records max per channel across every processed block/sample.
- RMS/VU smoothing, if implemented, uses sample-rate-derived coefficients and is independent of GUI refresh rate.

Bridge plane:

- Meter source owns lock-free scalar publication.
- Peak values use bounded max publication from the audio path and publisher-side pull via exchange/reset.
- RMS/VU values are atomic load/store.
- Clip flags are latched and pulled with exchange(false) or equivalent.
- No raw audio buffers cross the bridge.
- Existing shared-memory snapshots can remain for diagnostics, but meter semantics must not depend on GUI polling a whole snapshot at 10 Hz.
- The publisher is the formal owner of display-cadence meter frames. The Swift app consumes read-only shared-memory meter frames and never pulls or clears audio-thread atomics directly.

UI timer plane:

- Swift UI owns meter views and visual meter model.
- `TelemetryPoller` remains status cadence, not visual cadence.
- Meter visual timer runs at 30 Hz for bar meters. Use 60 Hz only if the selected style requires needle/inertia animation.
- Timer computes real elapsed `dt`.
- Timer consumes publisher-held peak/clip values from read-only meter frames.
- Timer applies visual-only fall, clip hold, peak hold, and invalidation.
- Timer is gated off when there is no active provider and no changing visual state.

Paint plane:

- `paint`/SwiftUI `Canvas` draws cached visual state only.
- No measurement, no bridge reads, and no semantic mapping in drawing code.
- Display mapping is deterministic and explicit: floor dB, max dB, warning dB, clip dB.
- Style controls shape, color, ticks, typography, spacing, and overlays.

## 4. Implementation Steps

### Step 1: Add Backend Meter Source

Create `vlc2ss_meter_source.h/.c`.

Core type:

```c
typedef struct vlc2ss_meter_source vlc2ss_meter_source_t;
```

Required behavior:

- `prepare(sample_rate, input_channels, output_channels, monitor_channels)`
- `reset()`
- `push_buffer(buffer, first_channel, channel_count, frames, role)`
- `pull_peak(role, channel)`
- `get_rms(role, channel)`
- `pull_clip_flag(role, channel)`

Use fixed capacities from existing schema:

- Input: `VLC2SS_MAX_INPUT_CHANNELS`
- Output: `VLC2SS_OUTPUT_CHANNELS`
- Monitor: `VLC2SS_MONITOR_CHANNELS`
- The meter source must use fixed-capacity storage prepared before playback. It must not allocate or resize after `Start()` accepts playback.

Audio-thread behavior:

- Iterate the buffer for every processed chunk, not only when a wall-clock cadence is due.
- For each channel:
  - ignore NaN/Inf for peak/RMS but increment nonfinite counter.
  - compute local chunk sample peak as `max(abs(sample))`.
  - update local RMS envelope state using sample-rate coefficients.
  - publish the chunk peak with at most one bounded atomic max operation per role/channel/chunk.
  - publish the chunk-final RMS/VU envelope with at most one atomic store per role/channel/chunk.
  - latch clip when `abs(sample) >= 1.0f` or the explicitly chosen threshold.
- Never allocate, free, resize, lock, log, open/write files, create JSON, scan directories, touch registry/lease files, set up IPC, wait on control channels, call blocking IPC, or call non-RT APIs in `push_buffer()`.
- Do not run an unbounded compare-exchange retry loop per sample. Any atomic max implementation must be bounded and proven lock-free on supported targets before it is allowed in the audio path.

### Step 2: Refactor `Play()` Meter Tap

In `modules/audio_output/vlc2ss.c`:

- Allocate/prepare meter source in `Start()` after channel counts and sample rate are known.
- Reset meter source in `Start()`, `FlushNow()`, `Stop()`, and stream-generation changes.
- In `Play()`, after input conversion and monitor downmix, push input and monitor buffers.
- After renderer/kernel output is complete and before backend write, push output buffer.
- Remove wall-clock sampling from `Play()` or reduce it to a non-RT notification that does not affect measurement.
- Move backend diagnostics polling out of `Play()` unless each function is proven realtime-safe and documented as `_rt`.

Ordering dependency: this step depends on Step 1.

### Step 3: Update Publisher/Telemetry Bridge

In `vlc2ss_telemetry_publisher.c`:

- Let `PublisherThread` pull meter source values at a defined cadence, for example 30 Hz.
- Pull peaks using exchange/reset semantics from the backend meter source.
- Copy smoothed RMS/VU values using atomic load.
- Pull clip flags with exchange and maintain optional publisher-side clip counts.
- Maintain publisher-owned display-frame peak hold and clip hold so a transient pulled from the audio source cannot disappear before the Swift app's next read.
- Continue publishing coherent shared-memory snapshots for the Swift app.
- Treat this as the single meter handoff path: audio source -> non-realtime publisher frame -> read-only Swift consumer. Do not add a parallel GUI direct-pull path unless a later work package intentionally replaces the shared-memory latest-frame architecture.

Schema options:

- Add explicit fields beside current `sample_peak_linear`/`rms_linear`, such as:
  - `peak_since_last_read_linear`
  - `rms_envelope_linear`
  - `vu_linear`
  - `clip_latched`
- Or preserve the current fields but update their contract and schema version.

Do not silently change semantics without updating schema/version docs and tests.
If shared-memory schema semantics change:

- Keep the payload fixed-size with no pointers, heap objects, or variable-length strings.
- Preserve backwards compatibility or deliberately bump the schema version.
- Update `vlc2ss-telemetry-dump --json`.
- Update the Swift C bridge and schema tests.
- Update stale-provider, torn-sequence, and frame-coherence tests.
- Update smoke assertions only after the publisher actually provides the new fields.

Ordering dependency: this step depends on Steps 1 and 2.

### Step 4: Fix Calibration And Naming

Choose one of two naming paths:

Deferred path: true VU:

- Backend publishes VU-style RMS envelope.
- 0 VU equals -18 dBFS RMS by default.
- UI labels can keep VU naming.
- Response mode controls visual response only, not measurement semantics.
- This is out of scope for this slice unless a separate standards-backed meter package is approved.

This slice: peak/RMS level meter:

- Rename Swift types/UI copy from `VUMeter*` to `LevelMeter*` or `PeakRmsMeter*`.
- Keep settings like reference and trim, but do not call it 0 VU.
- Use explicit dBFS mapping.

Required decision: implement the peak/RMS level meter path first. Add true VU only when the product explicitly needs VU calibration and the implementation uses a standards-backed meter design.

### Step 5: Add Swift Meter Visual Model

Create `MeterVisualModel.swift`.

Model inputs:

- A new bridge-level meter frame derived from the publisher-owned shared-memory payload.
- `MeterDisplaySettings`
- Role: input, monitor, output.
- Channel labels and counts.

Cached per-channel state:

- `currentPeakDb`
- `currentRmsDb`
- `shownPeakDb`
- `shownRmsDb`
- `heldPeakDb`
- `peakHoldRemaining`
- `clipHoldRemaining`
- `isClipped`

Timer behavior:

- Runs on main thread at 30 Hz for bars.
- Uses elapsed `dt`, not assumed frame duration.
- Converts linear values to dB once per update:
  - floor: -60 or -72 dBFS.
  - max: 0 dBFS.
  - negative/zero/nonfinite maps to floor.
- Consumes peak and clip state from the latest publisher-held meter frame.
- Applies:
  - peak fall, e.g. 18 dB/sec after 600 ms hold.
  - RMS fall/attack if visual smoothing is needed.
  - clip hold, e.g. 1000-2000 ms.
- Triggers repaint by mutating SwiftUI state only at visual cadence.

Ordering dependency: can begin after Step 3 defines bridge fields, but pure tests can be written first.

### Step 6: Rewrite Meter Drawing Around Cached State

Move meter drawing out of the general `DesignSystem.swift` into `MeterViews.swift`/`MeterStyle.swift`.

`Canvas` input should be:

- cached channel visual states.
- labels.
- style.
- static scale/tick configuration.

`Canvas` must not:

- read telemetry.
- call `displayLevel()`.
- decide peak/RMS measurement semantics.
- infer clip from normalized activity.

Draw:

- RMS fill/body.
- current peak or held peak cap.
- clip LED at top.
- dB tick marks and labels.
- channel labels.
- muted/unavailable state.

Ordering dependency: depends on Step 5.

### Step 7: Apply Visual Reference Style

Blocked until `STYLE_REFERENCE_GITHUB_URL` is replaced with a real URL.

When the URL exists:

1. Inspect repository license.
2. Record whether code/assets may be copied. Default to inspiration only.
3. Extract:
   - shape
   - orientation
   - scale/ticks
   - labels
   - colors
   - background
   - gradients/flat fills
   - clip indicator
   - peak hold
   - typography
   - spacing/proportions
   - animation cadence
4. Implement reusable style rules in `MeterStyle.swift`.
5. Keep the backend and `MeterVisualModel` unchanged.

Likely current target before reference is available:

- Dense vertical multichannel peak/RMS bars.
- Dark well background.
- Explicit dB ticks.
- Thin held peak cap.
- Small top clip LED.
- Monospaced channel labels.
- Color zones based on dB/clip, not arbitrary normalized activity.

## 5. MeterSource Design

Proposed C API:

```c
typedef enum {
    VLC2SS_METER_ROLE_INPUT,
    VLC2SS_METER_ROLE_OUTPUT,
    VLC2SS_METER_ROLE_MONITOR,
} vlc2ss_meter_role_t;

typedef struct {
    uint32_t sample_rate;
    uint32_t input_channels;
    uint32_t output_channels;
    uint32_t monitor_channels;
    double rms_time_constant_seconds;
    double vu_time_constant_seconds;
} vlc2ss_meter_source_config_t;

int vlc2ss_meter_source_prepare(vlc2ss_meter_source_t *source,
                                const vlc2ss_meter_source_config_t *config);
void vlc2ss_meter_source_reset(vlc2ss_meter_source_t *source);
void vlc2ss_meter_source_push_buffer(vlc2ss_meter_source_t *source,
                                     vlc2ss_meter_role_t role,
                                     const float *interleaved,
                                     uint32_t first_channel,
                                     uint32_t channel_count,
                                     uint32_t frames);
float vlc2ss_meter_source_pull_peak(vlc2ss_meter_source_t *source,
                                    vlc2ss_meter_role_t role,
                                    uint32_t channel);
float vlc2ss_meter_source_get_rms(vlc2ss_meter_source_t *source,
                                  vlc2ss_meter_role_t role,
                                  uint32_t channel);
bool vlc2ss_meter_source_pull_clip_flag(vlc2ss_meter_source_t *source,
                                        vlc2ss_meter_role_t role,
                                        uint32_t channel);
```

Implementation notes:

- C11 has no standard atomic float max. Use an atomic integer representation for non-negative linear amplitude, or a compare-exchange loop on `atomic_uint` holding the IEEE-754 float bit pattern for finite non-negative values.
- RMS envelope can store float bits atomically after audio-thread smoothing.
- Clip latch can use `atomic_bool`.
- Counts can remain diagnostic counters in the slower telemetry snapshot path.
- `reset()` clears peaks, RMS/VU envelope, clip latches, and counters.
- All atomics used from `push_buffer()` must be lock-free on supported targets. Add compile-time or startup assertions where practical, and do not accept an implementation that can fall back to hidden library locks.
- Use explicit memory ordering. Prefer relaxed operations for independent scalar meter values where correctness allows it; use acquire/release only where the reader needs ordering against a wider frame contract.
- Do not publish from the audio path with an unbounded retry loop. Compute local chunk values first, then perform bounded per-channel publication.

## 6. Meter View Design

Timer:

- Use 30 Hz for bar/LED meters.
- Use 60 Hz only if reference style requires needle inertia or highly animated glow.
- Compute `dt` from current time minus last frame time.

Pull/update:

- Consume publisher-held peak using the latest coherent shared-memory meter frame.
- Read RMS/VU envelope from that same frame.
- Consume publisher-held clip flag from that same frame.
- Convert to dBFS with explicit floor.
- Apply role trim in dB before display mapping.

Visual state:

- RMS body follows RMS/VU value.
- Peak cap follows peak value and then falls at defined dB/sec.
- Clip LED holds for defined duration.
- Silence decays to floor.

Paint:

- `Canvas` draws cached values only.
- No live bridge reads in drawing.
- No semantic smoothing in drawing.

Layouts:

- Monitor: always L/R.
- Input: actual input channel count and labels from telemetry layout where available.
- Output: 31 channels for current renderer output, prepared for future dynamic counts.

## 7. Visual Implementation Plan

Adopt now:

- Vertical dense meters for input and 31-channel output.
- Two wider vertical meters for stereo monitor.
- dBFS scale with a configurable floor.
- RMS fill plus peak cap overlay.
- Top clip LED per channel.
- Monospaced labels.
- Background grid tied to dB ticks.
- Warning/clip colors driven by dB/clip state.

Generalize into style layer:

- Palette.
- Bar geometry.
- Tick positions and label style.
- Peak cap thickness.
- Clip indicator shape.
- Fill mode: solid, gradient, LED segmented, mirror.
- Glow/reflection strength.

Keep in meter component:

- Channel count.
- Channel labels.
- Bounds and layout.
- Selection of visible tick labels based on available size.
- Accessibility labels where possible.

Avoid:

- Measurement code in view.
- Reference URL code copy before license review.
- Tying "Prism Glow", "LED Bars", or future visual styles to backend measurement semantics.
- Calling the physical sphere by name when the view is only showing rendered software output without hardware proof.

## 8. Tests And Verification

Backend tests in `test/modules/audio_output/vlc2ss.c`:

- Silence decays to floor or zeroes after reset.
- 0 dBFS sample peak reaches top/clip threshold.
- A one-sample transient between audio chunks is preserved by the backend meter source until the publisher pulls it, then remains visible in publisher-held frames for at least the configured hold duration.
- RMS/VU envelope is stable across block sizes.
- Zero-frame buffers do not crash and do not create bogus levels.
- Mono, stereo, and multichannel layouts keep independent channels.
- Output meter measures after renderer/kernel output and after any channel clearing.
- Clip latch survives until pulled.
- Reset on start/flush/stop clears meter state.
- No function called from `Play()` allocates, frees, resizes, locks, logs, opens/writes files, creates JSON, scans directories, touches registry/lease files, sets up IPC, waits on control channels, calls blocking IPC, or calls control-plane APIs unless explicitly marked RT-safe.
- Atomic meter publication from `push_buffer()` is lock-free and bounded.
- Publisher-held peak frames keep a one-sample transient visible for at least the configured hold duration even when the Swift app polls slower than the publisher.

Swift tests:

- Linear to dB mapping handles zero, negative, NaN, Inf, and >1.0.
- Peak cap holds then falls with elapsed `dt`.
- Clip hold remains visible for configured duration.
- RMS body and peak cap are independent.
- Input count follows actual telemetry count.
- Monitor never falls back to production output.
- Inactive/stale provider shows no fake activity.
- Visual model survives repeated open/close or start/stop.
- Resize calculations keep labels and bars in bounds.
- Visual timer stays stopped for no-provider/static-idle states and restarts only for active providers or pending visual decay/hold.
- Swift meter state consumes read-only publisher frames and never calls an audio-source pull/clear API directly.

Manual/automated checks:

- `swift test --package-path extras/vlc2ss/vlc2ssgui`
- `extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh`
- Deprecated VLC 4 harness-only:
  `VLC2SS_BUILD_DIR=build-v2 bash modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh`
- If a Meson/Ninja test target is already configured, run the existing `test/modules/audio_output/vlc2ss` target from the configured build directory.

## 9. Acceptance Criteria

The remediation is complete only when:

- No GUI code is called from the audio callback/path.
- No non-RT diagnostics/control-plane calls remain in the audio path unless proven safe and documented.
- `Play()` does not allocate, free, resize, open/write files, create JSON, scan directories, touch registry/lease files, set up IPC, wait on control channels, call blocking IPC, log, or use blocking locks.
- Any atomics touched from `Play()`/`push_buffer()` are lock-free and bounded on supported targets.
- Peak metering cannot miss a transient between UI frames.
- Peak handoff has exactly one owner: the non-realtime publisher pulls from the audio meter source, holds display-frame peaks/clips, and publishes read-only shared-memory meter frames for Swift.
- RMS/VU smoothing is independent of GUI refresh rate.
- UI refresh rate is explicit and justified.
- UI visual timers are gated off when no provider is active and no visual decay/hold is pending.
- `Canvas`/paint draws cached UI state only.
- Meter visual style matches the reference direction once the URL/license are supplied.
- Naming matches actual behavior: VU only if VU semantics exist; otherwise peak/RMS level meter.
- Mono, stereo, monitor, input, and 31-channel output behavior are correct.
- Clip indicator has a defined threshold and hold duration.
- Peak cap has a defined hold/fall behavior.
- The implementation is documented enough that future contributors know where measurement ends and display begins.

## 10. Risks And Migration Notes

- The reference visual style is blocked until `STYLE_REFERENCE_GITHUB_URL` is replaced with a real URL.
- Licensing may allow design inspiration but not code or asset reuse.
- Telemetry schema changes may require bridge and CLI dump updates.
- Existing tests expect VU naming and normalized activity; update them deliberately.
- Changing input expected count from fixed 9 to actual telemetry count can alter layout.
- Moving diagnostics out of `Play()` may expose hidden dependencies on up-to-date backend counters.
- A true atomic float max needs careful C implementation and tests. A per-sample CAS loop is not acceptable in the audio callback; publish bounded per-channel chunk maxima instead.
- GUI visual cadence can reintroduce idle CPU churn if it runs when no meter activity is present. Gate visual timers by provider/activity state.
