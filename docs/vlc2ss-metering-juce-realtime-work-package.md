# Work Package: VLC2SS JUCE-Style Realtime Metering

## Overview

Bring VLC2SS metering into conformity with JUCE practice and the real-time audio standard. Implement the numbered tasks in order.

When modifying code, ensure no new allocations or locks are introduced into the audio callback.

## Task 1: Introduce A Dedicated Lock-Free Latest-Value Handoff

### Objective

Create a small, thread-safe structure for transferring meter data from the C audio layer to the Swift UI layer.

### Action

Implement a single-writer, single-reader atomic exchange similar to SpatGRIS's `AtomicUpdater`. The audio thread should write the latest `peak_linear`, `rms_linear`, `clip_count`, `nonfinite_count`, and `sample_count` for each channel into a preallocated array, then publish a generation counter via `std::atomic<uint64_t>` or an equivalent C atomic.

The UI thread will poll this atomic counter and, when it changes, copy the latest meter data. This eliminates the need for the current `TelemetryRawPublishSignature` and ensures the UI always has the newest values.

### Constraints

- All memory used by the audio callback must be preallocated in the preparation phase.
- Use only atomic stores and loads in the callback.
- Do not use locks or dynamic allocation in the callback.
- The UI thread must not write to this structure.

## Task 2: Remove Signature-Based Gating In `TelemetryPoller`

### Objective

Ensure the UI refreshes on every poll when audio is running.

### Action

Delete or disable the `TelemetryRawPublishSignature` hashing and gating mechanism. Instead, always publish a new `TelemetrySnapshot` at the poll interval, for example 30 Hz, when audio is active.

Use the generation counter from Task 1 to avoid unnecessary copies if the data has not changed since the last poll, but never block UI refresh if audio is processing.

### Constraints

- The poller must never run in the audio thread.
- Polling should occur on a message-thread `Timer` or equivalent mechanism at a constant cadence.

## Task 3: Increase The UI Polling And Repaint Rate

### Objective

Match industry standards for VU-meter refresh rates, typically 24-60 Hz.

### Action

Modify `TelemetryPoller` to poll the audio data at a configurable rate, defaulting to 30 Hz instead of 10 Hz.

After polling, trigger a SwiftUI state update or call a closure that notifies the view to redraw. Ensure this timer is cancelled or runs at a lower rate, for example 10 Hz, when there is no audio data or the state is stale, to conserve CPU.

### Constraints

- Polling must be on the message thread.
- Do not exceed roughly 60 Hz to avoid saturating UI resources.

## Task 4: Implement Attack/Release Smoothing And Peak Hold On The Message Thread

### Objective

Provide smooth, visually pleasing meter behavior.

### Action

In Swift, create a per-channel envelope follower class that applies attack and release time constants, for example 10 ms attack and 300 ms release, to the linear peak values.

Use a simple exponential smoothing filter or replicate JUCE's `dsp::BallisticsFilter`. Maintain a peak-hold value that holds the maximum for a short duration, for example 500 ms, before decaying.

Compute decibel values:

```swift
dB = 20 * log10(max(smoothedValue, 1e-9))
```

Clamp values to a range such as `-60 dB` to `0 dB`. Provide the view with these decibel values and peak-hold flags.

### Constraints

- All smoothing and decibel conversion must occur on the UI/message thread.
- Do not perform expensive math in the audio callback.

## Task 5: Redesign The SwiftUI Meter Component

### Objective

Make the VU meter use the new smoothed values and dB mapping.

### Action

Modify `VUMeterRenderer` in `DesignSystem.swift`, or create a new component, to accept an array of smoothed dB values and an optional peak-hold indicator.

Draw each bar with height proportional to dB. For example, `-60 dB` maps to zero height and `0 dB` maps to full height. Optionally draw a small line or dot at the peak-hold position.

The component should simply draw from the precomputed display state. It must not compute RMS or peaks inside the paint function.

### Constraints

- The drawing code must not allocate every frame.
- Preload images or gradients during initialization.

## Task 6: Add dB Scaling And Adjustable Meter Range

### Objective

Provide meaningful meter levels with adjustable dynamic range.

### Action

Define a `MeterRange` struct with properties such as `minDb`, for example `-60 dB`, and `maxDb`, for example `0 dB`.

Use this to map linear values to normalized heights. Provide user preferences or constants for meter range. For example, a `-20 dBFS` signal should fill one-third of the meter if `minDb` is `-60 dB`.

### Constraints

- Keep conversions on the UI thread.
- Validate that `minDb < maxDb`.
- Handle negative infinity values gracefully.

## Task 7: Integrate With Existing C Telemetry Without Breaking The Audio Callback

### Objective

Ensure the audio path remains compliant with the real-time standard.

### Action

When introducing the new handoff structure from Task 1, ensure that `vlc2ss_level_telemetry` continues to compute peak/RMS per block and writes into the preallocated structure.

The only change in C code should be publishing to the atomic generation counter after filling the structure.

Do not add any dynamic allocation, locks, or UI calls to the audio callback. Test with maximum expected channels and block sizes to ensure the loop remains bounded.

## Task 8: Unit Tests And Performance Verification

### Objective

Validate correctness and performance.

### Action

Add unit tests for the Swift envelope follower to verify attack and release behavior.

Add tests to confirm that the new polling mechanism updates at the correct rate and never starves the UI of updates.

Instrument the audio callback to ensure that the meter handoff remains bounded and does not cause glitches, for example by measuring CPU usage or verifying there are no dropouts.

### Constraints

- Tests that involve audio should be run in an environment with deterministic block sizes.
- Use the real-time standard's guidelines for measuring worst-case execution time.

## Implementation Status

Completed on 2026-06-11.

- Slice 1: Added the dedicated lock-free C meter source handoff.
- Slice 2: Removed telemetry signature gating from the Swift poller path.
- Slice 3: Set active telemetry polling to a 30 Hz default with slower stale/no-provider cadences.
- Slice 4: Added Swift UI-side attack/release ballistics and peak hold.
- Slice 5: Updated VU rendering to consume precomputed display levels and peak-hold state.
- Slice 6: Added adjustable dB meter floor/range settings.
- Slice 7: Integrated the C handoff into telemetry publication without moving shared telemetry writes into the realtime callback.
- Slice 8: Added unit and bounded-loop verification for the C meter source, Swift poller cadence, Swift ballistics, and meter display semantics.

Verification:

```sh
ninja -C build-tests-v2 test/test_modules_audio_output_vlc2ss
./build-tests-v2/test/test_modules_audio_output_vlc2ss
swift test --package-path extras/vlc2ss/vlc2ssgui
rg -n "TelemetryRawPublishSignature|lastPublishedSignature" extras/vlc2ss/vlc2ssgui/Sources extras/vlc2ss/vlc2ssgui/Tests
git diff --check
```
