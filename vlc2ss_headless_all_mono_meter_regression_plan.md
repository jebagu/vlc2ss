# Work Package: Headless All-Mono Renderer And Meter Regression

Date: 2026-06-09
Owner: Codex
Status: plan only; do not execute yet
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## 1. Purpose

Build an automated headless regression suite for the path the user wants to
trust:

```text
input media -> VLC/libVLC -> vlc2ss audio output -> equal_mono_31 renderer
-> null/file backend -> telemetry publisher -> telemetry reader -> meter facts
```

The suite must prove that the all-mono renderer and telemetry/meter facts behave
correctly over repeated playback iterations, not just that one short smoke
managed to observe one active snapshot.

This plan is intentionally headless. It must not open `vlc2ssgui`, change the
system audio output, open a physical CoreAudio stream, or claim Sonic Sphere /
Dante output proof.

## 2. Why The Existing Smoke Is Not Enough

The existing `modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh`
is valuable, but it is too small for the behavior the user is questioning.

Current coverage:

- Builds the plugin/helper tools.
- Generates a 4-second stereo fixture.
- Plays through `bin/vlc2ss-headless-play`.
- Verifies `renderer_id == equal_mono_31`.
- Verifies active telemetry was observed twice with sequence advancement.
- Verifies raw output samples equal the average of input samples copied to all
  31 outputs.
- Verifies provider stale/no-provider after playback exit.

Gaps for this requested test:

- The fixture is short, so visual meter observation is easy to miss.
- It only requires any output level to have samples; it does not assert all
  31 output meter levels are populated and coherent across many snapshots.
- It does not sample telemetry continuously enough to prove meter trend
  stability.
- It does not run many iterations to catch provider-registry races, stale
  state, repeated-start leaks, sequence reuse, or intermittent callback/timing
  failures.
- It does not classify failure modes in a way that points to renderer,
  telemetry, file backend, provider lifecycle, or headless-playback failure.

## 3. Deliverables

Create these new test artifacts:

1. `modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh`
   - Top-level orchestrator.
   - Builds required targets once.
   - Creates deterministic fixtures.
   - Runs many headless iterations.
   - Writes one result directory per run under
     deprecated VLC 4 harness path
     `build-v2/vlc2ss-all-mono-meter-regression/`.
   - Fails with a concise summary and exact artifact paths.

2. `modules/audio_output/vlc2ss/tools/verify_all_mono_meter_regression.py`
   - Verifies raw output sample equality.
   - Verifies telemetry snapshots over time.
   - Verifies all 31 output meter channels are present, populated, and coherent.
   - Verifies renderer/backend/input/output identity.
   - Verifies sequence, rendered frames, timing reports, and provider cleanup.
   - Emits structured JSON summary for each iteration.

3. Optional helper extension to
   `modules/audio_output/vlc2ss/tools/make_smoke_fixture.py`
   - Add deterministic fixture variants if current fixture generation cannot
     create the required channel layouts.

4. Documentation update after the implementation slice
   - Add a short section to `modules/audio_output/vlc2ss/README.md`.
   - Add a short section to `extras/vlc2ss/vlc2ssgui/README.md` explaining that
     this is the headless proof behind the expected GUI meter behavior.

## 4. Non-Negotiable Boundaries

- Do not execute this plan while writing it.
- Do not launch GUI apps.
- Do not call `open`.
- Do not touch `/Applications/VLC.app`.
- Do not copy plugins into installed VLC apps.
- Do not use `--vlc2ss-output=coreaudio` or `--vlc2ss-output=default`.
- Use only `file` or `null` backend.
- Do not change the user's system audio output.
- Do not claim physical Sonic Sphere output.
- Do not add any work to `Play()` that violates realtime rules.

## 5. Test Modes

### Mode A: File Backend, Full Output Verification

Use `file` backend so the test can verify exact rendered samples:

```text
backend=file
renderer=equal_mono_31
output=iteration-N/output.f32
telemetry=iteration-N/telemetry-samples.ndjson
```

Assertions:

- Raw output byte count equals `frames * 31 * sizeof(float)`.
- For every rendered frame, all 31 output samples equal the input-channel
  average for that frame.
- No output channel diverges from any other output channel.
- Rendered frame count is consistent with fixture duration within acceptable
  VLC start/stop tolerance.

### Mode B: Null Backend, Telemetry-Only Stress

Use `null` backend for quicker repeated lifecycle checks without file writer
I/O.

Assertions:

- Renderer identity remains `equal_mono_31`.
- Output channel count remains 31.
- Output meter snapshots populate all 31 channels.
- Sequence, rendered frames, and timing counters advance during playback.
- Provider becomes stale or unavailable after exit.

## 6. Fixture Matrix

Start with deterministic WAV fixtures generated locally.

Required fixtures:

1. `mono_440_10s.wav`
   - One channel, 10 seconds.
   - Expected output: all 31 channels equal the mono input.

2. `stereo_440_660_10s.wav`
   - Two channels, 10 seconds.
   - Expected output: all 31 channels equal `(L + R) / 2`.
   - This is the main visual-meter equivalent.

3. `stereo_left_only_10s.wav`
   - Left channel active, right channel zero.
   - Expected output: all 31 channels equal `L / 2`.
   - Catches channel averaging assumptions.

4. `stereo_antiphase_10s.wav`
   - Left is `x`, right is `-x`.
   - Expected output: near silence on all 31 channels.
   - This prevents interpreting cancellation as a meter failure.

5. `six_channel_weighted_10s.wav`
   - Six channels with different deterministic low amplitudes/frequencies.
   - Expected output: all 31 channels equal average of six inputs.
   - Catches input-channel-count handling beyond stereo.

6. `stereo_440_660_60s.wav`
   - Longer run for sustained telemetry trend.
   - Used only in a smaller number of iterations because it is slower.

Optional later fixtures:

- 8-channel bed.
- Fixture with short silence at head and tail.
- Fixture with amplitude ramp to validate meter trend direction.
- User-provided media, converted or used directly only after deterministic
  fixtures pass.

## 7. Iteration Plan

The first implementation should expose these parameters:

```sh
RUNS=25
LONG_RUNS=3
VLC2SS_BUILD_DIR=/absolute/path/to/deprecated-vlc4-build-v2
VLC2SS_REGRESSION_BACKENDS=file,null
```

Default run plan:

1. Build once:
   - `vlc2ss_plugin`
   - `dummy_plugin`
   - `filesystem_plugin`
   - `wav_plugin`
   - `araw_plugin`
   - `bin/vlc-static`
   - `vlc2ss-telemetry-dump`
   - `vlc2ss-headless-play`

2. Run all required fixtures once in file mode.

3. Run the main stereo fixture 25 times in file mode.

4. Run the main stereo fixture 25 times in null mode.

5. Run the 60-second sustained fixture 3 times in file mode.

6. After every playback:
   - Verify process exit status.
   - Verify output if file mode.
   - Verify telemetry sample series.
   - Verify stale/no-provider cleanup.
   - Save logs, telemetry, raw output path, and JSON summary.

7. At the end:
   - Emit `summary.json`.
   - Emit `summary.md`.
   - Exit nonzero if any iteration failed.

## 8. Telemetry Sampling Requirements

During playback, collect telemetry every 50 ms by invoking:

```sh
deprecated VLC 4 harness path: build-v2/bin/vlc2ss-telemetry-dump --json --once
```

Store successful samples as newline-delimited JSON:

```text
iteration-N/telemetry-samples.ndjson
```

Also store failed read attempts separately:

```text
iteration-N/telemetry-read-errors.log
```

Sampling assertions:

- At least 10 active telemetry samples for each 10-second run.
- At least 60 active telemetry samples for each 60-second run.
- Every active sample used for pass/fail must report:
  - `status == active`
  - `renderer_id == equal_mono_31`
  - `output_channel_count == 31`
  - `sequence > 0`
  - `rendered_frames > 0`
  - `timing_report_count > 0`
- Across the active sample series:
  - `sequence` must advance.
  - `rendered_frames` must advance.
  - `heartbeat_unix_ms` must advance or remain coherent with sequence advance.
  - `file_ring_overrun_count == 0`
  - `level_stats_drop_count == 0`

Meter assertions:

- `output_levels` length is exactly 31.
- For non-silent fixtures, every output level must have `sample_count > 0` in
  at least one active sample.
- For non-silent fixtures, every output channel must show nonzero
  `sample_peak_linear` or nonzero `rms_linear` in at least one active sample.
- For all-mono renderer output, output meter channels should be numerically
  equal or near-equal within a tight tolerance at comparable snapshots.
- Sub/LFE output index 30 must follow the same level behavior as channels
  0-29 in `equal_mono_31`.
- For antiphase fixture, output meters should be near silence; if they are not,
  classify that as an averaging/rendering failure.

Input assertions:

- `input_channel_count` must match fixture channels.
- For active input fixtures, input levels should show expected active channels.
- For left-only fixture, right input meter should be near zero while output
  meters still show averaged activity at half level.

## 9. Failure Classification

Every failed iteration should report one primary class:

- `build_failure`
- `headless_playback_exit_failure`
- `no_active_provider_observed`
- `wrong_renderer`
- `wrong_backend`
- `wrong_channel_count`
- `rendered_output_missing`
- `rendered_output_size_mismatch`
- `rendered_output_sample_mismatch`
- `telemetry_sequence_stalled`
- `rendered_frames_stalled`
- `meter_channels_missing`
- `meter_channels_not_all_active`
- `meter_channels_not_equal`
- `input_meter_unexpected`
- `overrun_or_drop`
- `provider_cleanup_failure`
- `unexpected_silence`
- `unexpected_activity`

The summary must include:

- fixture name
- backend
- iteration number
- provider ID if known
- log path
- telemetry path
- rendered output path when present
- first failing assertion
- enough numeric detail to debug without rerunning immediately

## 10. Implementation Slices

### Slice 1: Headless Plan Harness

Create the top-level shell script with parameter parsing, result-directory
layout, build step, and one fixture/one iteration file-backend run.

Acceptance:

- Script can be read and reviewed without executing.
- It may reuse deprecated VLC 4 `build-v2` by default only as a legacy
  development harness.
- It never launches GUI or CoreAudio/default backend.

### Slice 2: Verifier

Create the Python verifier for raw output and telemetry sample series.

Acceptance:

- Verifier accepts fixture path, raw path, telemetry NDJSON path, backend, and
  expected input channel count.
- It can classify failures with machine-readable JSON.
- It has small unit-testable pure functions for sample equality and telemetry
  trend checks.

### Slice 3: Fixture Matrix

Extend or wrap fixture generation for mono, stereo, left-only, antiphase,
six-channel, and long-stereo fixtures.

Acceptance:

- Fixture generation is deterministic.
- Fixture metadata is recorded in `fixtures.json`.
- Verifier can derive expected all-mono output from fixture samples.

### Slice 4: Iteration Loop

Run repeated file and null backend iterations and aggregate summaries.

Acceptance:

- Failed iterations do not erase artifacts.
- The script produces `summary.json` and `summary.md`.
- One failure causes final nonzero exit, but later diagnostics are preserved if
  already captured.

### Slice 5: CI/Developer Integration

Document the command and optionally wire it into the GUI smoke checklist as an
explicit extended regression, not as the default quick smoke.

Acceptance:

- README states runtime expectation and hardware boundary.
- Existing quick smoke remains fast.
- Extended regression is discoverable for suspected meter/rendering issues.

## 11. Manual Review Checklist After Implementation

Before trusting the regression:

1. Read `bin/vlc2ss-headless-play.c` and confirm it forces:
   - `--aout=vlc2ss`
   - `--vlc2ss-renderer=equal_mono_31`
   - backend passed by argument or default `file`
2. Confirm the test never selects `default` or `coreaudio`.
3. Confirm telemetry polling does not require the GUI.
4. Confirm raw-output verification checks every frame and every output channel.
5. Confirm all 31 output meter channels are asserted, including index 30.
6. Confirm stale/no-provider cleanup is checked after every iteration.
7. Confirm failure messages identify where to look next.

## 12. Expected Outcome

If this passes, we can say:

- VLC is decoding the fixture.
- `vlc2ss` is selected as the VLC audio output.
- `equal_mono_31` is active.
- The renderer produces exactly 31 equal output channels.
- Telemetry reports active playback over time.
- The meter data source reports all 31 output channels moving for active
  non-silent material.
- The provider lifecycle cleans up between runs.

We still cannot say:

- Audio reached Sonic Sphere hardware.
- Dante Virtual Soundcard output worked.
- CoreAudio physical output worked.
- The visible GUI rendered every meter correctly.

Those remain separate physical-output and visual-GUI validation gates.

## 13. First Command To Run Later

After this plan is implemented, the first command should be:

```sh
cd /Users/jeremyguillory/Documents/vibecode-projects/vlc2ss
VLC2SS_BUILD_DIR="$PWD/build-v2" \
RUNS=25 \
LONG_RUNS=3 \
bash modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh
```

Do not run it until the user explicitly approves execution.
This is a deprecated VLC 4 harness command. Do not treat its result as stable
VLC 3.0.23 packaging or install proof.
