# Metering Audit

Date: 2026-06-10

## 1. Executive Summary

The active repository does not contain a JUCE `AudioProcessor`, `AudioProcessorEditor`, `processBlock()`, `LookAndFeel`, or JUCE meter component implementation. The current metering implementation is a VLC audio-output module in C plus a standalone SwiftUI control app:

- Audio/backend: `modules/audio_output/vlc2ss.c`
- Measurement helpers: `modules/audio_output/vlc2ss/vlc2ss_level_telemetry.c`
- Lock-free handoff: `modules/audio_output/vlc2ss/vlc2ss_spsc_ring.c`
- Shared-memory publisher/reader: `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c`, `modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c`
- Swift bridge: `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSTelemetryBridge/VLC2SSTelemetryBridge.c`
- UI polling/model/drawing: `TelemetryPoller.swift`, `TelemetrySnapshot.swift`, `VUMeterDataModel.swift`, `MainTabView.swift`, `DesignSystem.swift`

Overall health: the current backend is better than a direct GUI-from-audio implementation because the audio path does not call SwiftUI, repaint, or component APIs. It measures scalar data in the audio-output path, pushes records through a preallocated SPSC ring, and publishes snapshots from a low-priority publisher thread. That is directionally sound.

Biggest risks:

- Critical: the audio-output `Play()` path still performs backend diagnostics calls and telemetry setter work every rendered chunk. These are not GUI calls, but they are non-measurement side effects in the realtime path and should be audited or moved out of the callback path.
- High: peak measurement is intentionally sampled/throttled in `Play()` before publication. It can miss short transients because only one recent slice is measured when `next_level_stats_date` expires.
- High: the current bridge publishes merged snapshot windows, not an atomic max-since-last-GUI-read source. Peaks are not pulled with `exchange(0)` by the UI.
- High: the UI calls these meters "VU", but the backend measures sample peak and window RMS. There is no backend VU smoothing, no VU time constant, no calibrated 0 VU source, and no VU-specific ballistics.
- Medium: SwiftUI meter drawing maps already-normalized activity, not explicit dBFS. dB floor, warning zones, clip hold, and peak hold/fall are not defined as separate visual state.
- Medium: the visual style reference URL was not supplied. The work package contained the placeholder `STYLE_REFERENCE_GITHUB_URL`, so license and visual extraction from that project are blocked.

Recommendation: keep the broad separation of backend measurement, bridge, and view, but rewrite the meter source/visual-state design rather than patching the current VU views in place. The C telemetry path can be refactored into a real meter source; the SwiftUI meter view should become a display of cached visual state rather than recomputing meter semantics in `Canvas` drawing.

Backend changes are required for trustworthy peak capture. View changes are required for correct naming, calibration, visual ballistics, and reference-style adoption.

## 2. Current Architecture

### Audio Plane

`modules/audio_output/vlc2ss.c` implements the VLC audio-output module. `Play()` receives decoded interleaved PCM, converts input to FL32, optionally computes a stereo monitor downmix, renders to the 31-channel output buffer, computes level telemetry at a throttled 30 Hz cadence, writes the rendered output to the selected backend, and updates telemetry counters.

The level tap points are:

- Input: after VLC has decoded and after `vlc2ss_pcm_to_f32_interleaved()` converts the current chunk to interleaved float.
- Monitor: after `vlc2ss_monitor_downmix_stereo_f32()` creates the stereo Dolby Lo/Ro preview from input.
- Output: after renderer/kernel output is written into `sys->output_f32_30_1`, before `vlc2ss_backend_write_f32_interleaved()`.

The current audio-plane measurement is not JUCE-style `processBlock()` metering. It is VLC audio output callback-style metering.

### Bridge Plane

`vlc2ss_level_stats_compute_deferred_with_monitor()` computes per-record sample peak, sum of squares, sample counts, clip counts, and nonfinite counts. `vlc2ss_telemetry_publisher_push_stats_rt()` pushes the full record into a preallocated SPSC ring. The publisher thread drains that ring, merges records into a snapshot, and writes the snapshot into shared memory using sequence start/end fields.

This is lock-free for the audio-to-publisher handoff, but it is not an atomic scalar meter source where the UI reads `exchange(0)` peak values. The UI reads whole shared-memory snapshots.

### UI Timer Plane

`TelemetryPoller` owns a Foundation `Timer` and polls active providers every 0.1 seconds, stale providers every 0.5 seconds, and missing providers every 1 second. Reads happen on a utility queue, then snapshots publish on the main thread if a raw signature changed.

There is no dedicated 30-60 Hz meter animation timer. The polling cadence is transport/telemetry cadence, not visual ballistics cadence.

### Paint Plane

`VUMeterPanel` in `DesignSystem.swift` uses SwiftUI `Canvas`. `VUMeterRenderer.draw()` derives background, geometry, bar fills, labels, warning/danger colors, and peak cap placement from the current levels on each draw.

`Canvas` does not read audio or shared memory directly, which is good. However, it reads telemetry-derived model values directly and applies display mapping inside the view. There is no separate cached visual meter state containing `shownPeakDb`, `shownRmsDb`, `peakHoldDb`, or `clipHoldRemaining`.

### Data Flow From Audio To Pixels

1. VLC calls `modules/audio_output/vlc2ss.c:Play()`.
2. `Play()` chunks the block by `sys->max_block_frames`.
3. The chunk is converted to interleaved float in `sys->input_f32`.
4. Monitor preview is computed into `sys->monitor_f32_stereo`.
5. Renderer/kernel output is computed into `sys->output_f32_30_1`.
6. At a throttled cadence, `Play()` selects the last up-to-`sample_rate / 30` frames of the chunk and calls `vlc2ss_level_stats_compute_deferred_with_monitor()` or the equal-mono fast path.
7. The stats record is pushed to the SPSC ring.
8. `PublisherThread` wakes every 20 ms, drains pending records, merges peaks and RMS sums, and writes a coherent shared-memory snapshot.
9. `TelemetryPoller` reads shared memory every 100 ms while active.
10. `TelemetryReader.swift` converts C levels into `TelemetryLevel`.
11. `VUMeterDataModel` selects input, monitor, and output banks.
12. `VUMeterDisplaySettings.displayLevel()` maps max(sample peak, RMS) to an activity value using `referenceDbFS`, role trim, and response shaping.
13. `VUMeterPanel` passes display levels to `VUMeterRenderer.draw()`.
14. `Canvas` draws vertical, LED, or mirror bars.

## 3. Findings

| File | Class/Function | Issue | Severity | Why It Matters | Recommended Action |
| --- | --- | --- | --- | --- | --- |
| `modules/audio_output/vlc2ss.c` | `Play()` | Meter stats are throttled by wall-clock `next_level_stats_date`, and only the last slice of the current chunk is measured when due. | High | A transient that happens between telemetry sampling instants can be missed entirely. This violates max-since-last-GUI-read peak behavior. | Replace throttled sampling with every-chunk meter pushes or a processor-owned meter source that records atomic max per channel for every processed sample/chunk. |
| `modules/audio_output/vlc2ss.c` | `Play()` | Backend diagnostics are fetched and telemetry diagnostic setters are called from the audio-output path after each backend write. | Critical | Even if current functions are cheap, diagnostics/control-plane work in the realtime path is a hard maintenance risk. It can grow locks, syscalls, or allocation. | Move backend diagnostics publication to a non-realtime publisher/control thread, or prove and document each `_rt` safe call. |
| `modules/audio_output/vlc2ss.c` | `Play()` | Telemetry publication uses queue push, not atomic peak exchange semantics. | High | Queue overflow drops records, and the UI cannot pull and clear peaks exactly at display cadence. | Add a `MeterSource`/latest-value bridge with atomic max for peaks and latched clip flags. Keep queue snapshots only for slower diagnostics if needed. |
| `modules/audio_output/vlc2ss/vlc2ss_level_telemetry.c` | `compute_interleaved_bank()` | Measures sample peak and window RMS only. No smoothed RMS/VU envelope. | Medium | UI "VU" presentation is not backed by VU-style measurement. RMS depends on the publication window rather than a sample-rate time constant. | Rename as peak/RMS levels or add audio-thread RMS/VU smoothing with sample-rate-derived coefficients. |
| `modules/audio_output/vlc2ss/vlc2ss_level_telemetry.c` | `compute_interleaved_bank()` | Counts clips only when `abs(sample) > 1.0f`, not `>= 1.0f`. | Medium | A full-scale sample exactly at +/-1.0 may visually reach the top but not latch clip, depending on expected clip semantics. | Define threshold explicitly. For digital full scale, prefer `>= 1.0f` if the UI labels it clip. |
| `modules/audio_output/vlc2ss/vlc2ss_level_telemetry.c` | `compute_interleaved_bank()` | Invalid channel counts silently produce records with channel counts set but zero level arrays. | Medium | If `input_channels` or `output_channels` exceeds the fixed max, downstream may see a high count with empty levels. | Clamp counts in the record or mark record invalid/drop it before publication. |
| `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c` | `PublisherThread()` | Snapshot levels reset only when at least one stats record is received; if playback stops without stop/stale transition yet, old levels can persist until a new record or state change. | Medium | Meters can hold stale activity if the provider remains active but no new stats arrive. | Add decay/zero publication on stream generation change, stop, pause, underrun, or no-stats timeout. |
| `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c` | `merge_record()` | Merges per-window records into a publisher snapshot. This preserves max among queued records but is not max-since-GUI-read. | High | Publisher cadence and GUI cadence are independent. Peaks can be overwritten/cleared before a slow GUI poll observes them. | Give the GUI/visual timer a pull API or publish held peaks with defined decay/hold semantics. |
| `modules/audio_output/vlc2ss/vlc2ss_spsc_ring.c` | `vlc2ss_spsc_ring_Push()` | Preallocated and lock-free, but copies a large record per push. | Low | This is acceptable for current fixed 30 Hz stats, but becomes expensive if every block is pushed. | For every-block metering, prefer compact per-channel atomics or smaller records. |
| `modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c` | `read_shm_name()` | Shared-memory read uses sequence fields to get a coherent snapshot. | Keep | This is the right shape for cross-process snapshots. | Keep for diagnostics/status snapshots. Do not use it as the only mechanism for high-quality meter ballistics unless publication semantics are upgraded. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSTelemetryBridge/VLC2SSTelemetryBridge.c` | `bridge_copy_read_result()` | Direct copy bridge is simple and schema-checked. | Keep with adjustment | Safe for snapshot transfer, but it exposes raw sample peak/RMS as if they are display-ready. | Keep bridge, add fields or derived source type names when backend publishes peak/RMS/VU separately. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetryPoller.swift` | `TelemetryPollCadence` | Active cadence is 0.1 s, or 10 Hz. | High | 10 Hz is too slow for polished meters and means visual movement depends on telemetry reads, not display time. | Keep as telemetry poller; add a separate 30 or 60 Hz visual meter model/timer that uses elapsed `dt`. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetryPoller.swift` | `readNow()` | Publishes only when raw signature changes and intentionally ignores sample count changes. | Medium | Good for idle CPU, but it prevents continuous decay and visual ballistics unless the view owns a separate timer. | Keep churn suppression for snapshots, but decouple visual animation state from snapshot publication. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetrySnapshot.swift` | `TelemetryLevel.displayActivity` | Clamps max(sample peak, RMS) as linear 0-1 activity. | Medium | Display mapping is not explicit dBFS and mixes peak/RMS semantics. | Replace display activity with explicit `peakDb`, `rmsDb`, floor, and role calibration functions. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetrySnapshot.swift` | `VUMeterDisplaySettings.displayActivity()` | Uses `max(samplePeakLinear, rmsLinear)` and normalizes against `referenceDbFS * 4`. | High | This is not VU calibration; it hides whether the meter is peak, RMS, or VU. | Split peak and RMS display values. If VU is desired, define 0 VU = -18 dBFS RMS and VU ballistics. Otherwise rename UI to peak/RMS meters. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/VUMeterDataModel.swift` | `VUMeterDataModel` | Input expected count is fixed to 9, regardless of actual telemetry input channel count. | Medium | Mono/stereo/multichannel input views can show padded channels or wrong labels. | Use `snapshot.inputChannelCount` for visible count, with a documented max and channel labels from actual VLC layout. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/VUMeterDataModel.swift` | `VUMeterDataModel` | Output bank title is `Sonic Sphere Analysis Meter`. | Low | This is an analysis meter for software-rendered output, not physical Sonic Sphere proof. | Rename to `Spatial Output Analysis` or similar unless hardware proof is explicitly present. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/DesignSystem.swift` | `VUMeterPanel` | View computes display levels from raw telemetry each render. | Medium | Measurement, display mapping, and paint are coupled in the view. | Introduce `MeterVisualModel` with cached `shownPeakDb`, `shownRmsDb`, clip hold state, and labels. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/DesignSystem.swift` | `VUMeterRenderer.draw()` | `time` is always passed as `0`; hue animation code is inert. | Low | Dead animation parameter obscures the intended visual behavior. | Remove time-based color motion or drive it from a visual timer intentionally. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/DesignSystem.swift` | `drawPeakCap()` | Peak cap is drawn at current level only. No peak hold, no fall rate. | High | A peak tick should hold/fall independently from current RMS/level. Current cap is just a marker on the current bar. | Add per-channel peak-hold state in visual model, with hold time and dB/sec fall. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/DesignSystem.swift` | `drawBackground()` | Grid lines are unlabeled and not mapped to explicit dB or VU ticks. | Medium | Users cannot read level meaning. | Add style-defined ticks and labels, e.g. -60, -36, -18, -12, -6, 0 dBFS or VU scale if calibrated. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUIApp/DesignSystem.swift` | `drawSpectrumBars()` / `drawMirrorBars()` | Warning/danger thresholds are normalized activity thresholds, not dBFS or clip thresholds. | Medium | Color zones may not correspond to signal reality. | Define zones in dBFS or clip state. |
| `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/ActiveProfile.swift` | `VUMeterVisualStyle` | Multiple visual styles are supported in profile, but they are all tied to the same semantic mapping. | Medium | Visual style should be replaceable without changing audio measurement. | Keep visual style enum, but feed it from a style-neutral visual state model. |
| `test/modules/audio_output/vlc2ss.c` | `test_level_stats()` | Tests validate sample peak/RMS math, deferred RMS, merge behavior, nonfinite and clip counts. | Keep with additions | Good existing coverage, but no transient-between-UI-frames test or visual-state test. | Keep and add tests for max-since-read, reset, zero frames, and every-block transient preservation. |
| `extras/vlc2ss/vlc2ssgui/Tests/VLC2SSGUICoreTests/VUMeterDataModelTests.swift` | meter model tests | Tests verify no placeholder activity and publish suppression. | Keep with additions | Useful guard against idle churn, but no dB mapping, clip hold, peak hold/fall, or resize visual model tests. | Add pure Swift visual model tests. |

## 4. Calibration Assessment

Current measured quantities:

- `sample_peak_linear`: maximum absolute finite sample in the measured window.
- `rms_linear`: square root of average sample square across finite samples in the measured window. In the audio path this is deferred and finalized by the publisher thread.
- `clip_count`: count of finite samples with absolute value greater than 1.0.
- `nonfinite_count`: count of NaN or Inf samples.

Current meter names:

- `VUMeterPanel`, `VUMeterDataModel`, `VUMeterDisplaySettings`, and `VUMeterVisualStyle` use VU naming.
- The current implementation is not a true VU meter. It is a peak/RMS level meter with UI shaping.

Defined dB range:

- No explicit display floor such as -60 dBFS or -72 dBFS is used for the main bars.
- `referenceDbFS` exists with default -18 dBFS, but it is used to normalize raw activity rather than calibrate a VU envelope.

VU reference:

- UI exposes "0 VU Reference", default -18 dBFS.
- Backend does not publish VU-smoothed RMS, and UI does not implement VU integration time or 0 VU ballistics. The label is therefore misleading.

Peak behavior:

- Backend computes sample peak inside a measured window.
- Publisher merges max among queued records.
- UI does not pull/clear peaks and does not preserve a peak tick independently.
- Short peaks can be missed by the current audio-plane throttle.

RMS/VU behavior:

- Backend computes window RMS, not smoothed RMS/VU.
- UI response modes apply nonlinear visual shaping to the normalized activity.
- RMS behavior depends on the sampled publication window, not a sample-rate-derived smoothing coefficient.

Clip behavior:

- Backend counts `abs(sample) > 1.0f`.
- UI does not show a latched clip indicator with hold duration.
- Danger color appears above normalized activity threshold `0.94`, not from clip state.

Channel behavior:

- Input telemetry supports up to 32 input channels, but the UI input bank expects 9 channels.
- Output telemetry supports 31 channels.
- Monitor telemetry supports 2 channels and does not fall back to production meters, which is correct.
- Equal-mono output has a repeated-output optimized measurement path.

## 5. Thread-Safety Assessment

Audio-thread safety:

- No evidence found of the audio-output `Play()` path calling SwiftUI, repaint, Component, MessageManager, AsyncUpdater, or other GUI APIs.
- Scratch buffers are allocated in `Start()`, not in `Play()`.
- Level stats records are stack-allocated in `Play()` and pushed into a preallocated SPSC ring.
- `vlc2ss_spsc_ring_Push()` uses atomics and `memcpy`; no lock or allocation.
- Concern: `Play()` calls backend diagnostics and telemetry setter functions that are not named `_rt` except some counter updates. This should be treated as realtime-risk until audited function by function.
- Concern: `Play()` uses `vlc_tick_now()` for throttling meter stats. A clock call in the callback path is not a GUI violation, but it is avoidable if metering becomes every-block with a non-realtime publisher cadence.

Message-thread safety:

- `TelemetryPoller` publishes snapshots on the main thread and performs blocking reads on a utility queue.
- SwiftUI views draw from immutable value snapshots, not raw shared memory.

Atomic usage:

- Audio-to-publisher uses a preallocated SPSC ring with atomic read/write indices.
- Publisher-to-reader uses shared memory with sequence fields and release fences.
- This supports coherent snapshots, but not atomic scalar peak pull semantics.

Race risks:

- Whole snapshot reads are protected against torn shared-memory reads by sequence checks.
- UI visual state is not separated; current `Canvas` recomputes from snapshot values. This is safe but limits ballistics.
- Queue overflow is handled by `level_stats_drop_count`, but dropped records can mean dropped meter events.

Lifetime risks:

- Meter state is not owned by a Swift editor/view, so it does not disappear when the GUI closes.
- Publisher lifetime is tied to VLC audio output stream lifetime.
- UI can open/close independently and read provider registry/shared memory.

## 6. Visual Style Assessment

### Reference URL Status

The work package still contains the placeholder `STYLE_REFERENCE_GITHUB_URL`. No concrete GitHub URL was supplied, so the visual reference project, license, code, and screenshots could not be inspected.

License status: blocked. Do not copy code or visual assets from the reference until the URL and license are known.

### Current VLC2SS Visual Language

Current meter shapes:

- Vertical bar meter for `Prism Glow`, `Classic Spectrum`, and `LED Bars`.
- Center-split mirror bars for `Mirror`.
- Bars are narrow with rounded corners up to 4 px.

Current orientation:

- Vertical bars, bottom-up for spectrum/LED styles.
- Center-out for mirror style.

Current scale:

- Normalized 0-1 activity.
- Grid lines exist visually but are not labeled and are not tied to dBFS/VU values.

Current labels:

- Monospaced channel labels beneath bars.
- Label density is all labels up to 32 channels.

Current colors:

- Dynamic hue by channel for most bars.
- Warning above normalized activity `0.78`.
- Danger above normalized activity `0.94`.
- Prism glow uses shadow filters and a fixed multi-color gradient.

Current background:

- Dark gradient well with horizontal grid lines.
- Meter panels sit inside rounded panel backgrounds.

Current clip indicator:

- No dedicated clip indicator.
- Danger color is threshold-based, not clip-count/clip-flag based.

Current peak hold:

- `drawPeakCap()` draws a cap at the current activity level only.
- No hold or decay.

Current typography:

- Small bold system fonts and monospaced labels.

Current animation feel:

- No independent animation timer. The `time` parameter exists but is passed as `0`.
- Movement depends on telemetry snapshot changes at active 10 Hz polling.

### Recommended Target Visual Design

Until `STYLE_REFERENCE_GITHUB_URL` is supplied, target a clean peak/RMS bar-meter style that can later absorb the reference:

- Use vertical bars for multichannel banks, because 31 channels need dense scanning.
- Keep stereo monitor as two larger vertical bars with explicit L/R labels.
- Define a dBFS scale with floor -60 dBFS or -72 dBFS and max 0 dBFS.
- Draw tick lines at meaningful values, for example -60, -36, -18, -12, -6, 0 dBFS.
- Show RMS as filled body and sample peak/held peak as a thin cap/tick.
- Show clip as a small top LED/latch per channel with hold duration.
- Keep rendering style separate from meter source. The style may change shape, color, and labels, but not measurement semantics.
- Avoid physical-output implication unless physical proof exists; call software-rendered output meters "Spatial Output" or "Renderer Output".

## 7. Final Recommendation

Decision: refactor backend metering and rewrite the meter view architecture.

Keep:

- The existing C telemetry schema as a diagnostic/status snapshot channel, with compatible additions.
- `vlc2ss_spsc_ring` for low-rate diagnostics and status records.
- Shared-memory sequence snapshot pattern.
- `TelemetryPoller` as a status/telemetry poller.
- Existing tests that prove peak/RMS math, schema size, bridge shape, and idle publish suppression.

Rewrite/refactor:

- Replace throttled latest-window measurement in `Play()` with every-block measurement into a processor/backend-owned meter source.
- Publish peaks as max-since-last-read or max-since-last-publisher-frame, not latest sampled block.
- Add sample-rate-based RMS/VU smoothing in the audio/backend plane if the UI keeps VU naming.
- Add clip latch semantics.
- Add a Swift `MeterVisualModel` that runs on the message/main thread at 30 or 60 Hz, computes elapsed `dt`, pulls or receives latest meter values, and applies visual-only peak fall, clip hold, and repaint cadence.
- Move dB mapping and calibration out of `Canvas` paint code.
- Rename VU types/UI unless VU semantics are implemented end-to-end.

Major risks:

- The current UI may look active while missing short transients.
- Refactoring the bridge may require telemetry schema migration and Swift bridge updates.
- If visual reference licensing is restrictive, the implementation must use only design inspiration, not copied code/assets.
- Changing input bank channel count from fixed 9 to actual telemetry count could alter current layout and tests.

Suggested implementation sequence:

1. Add backend meter source and tests for every-block peak preservation.
2. Add bridge fields/API for peak pull, RMS read, and clip pull/hold.
3. Add Swift meter source adapter and visual model tests.
4. Update meter UI naming and drawing to use cached dB state.
5. Apply concrete visual reference style after the missing GitHub URL and license are available.
6. Run Swift tests plus the VLC2SS audio-output tests/smokes.

