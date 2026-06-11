# VLC2SS Headless Bug Investigation Report

Date: 2026-06-10
Source of truth: `vlc2ss_buglist.md`

## Plan

Run every bug through the strongest headless lane that can prove or disprove it
without launching the GUI, touching `/Applications/VLC.app`, changing CoreAudio
defaults, or claiming Sonic Sphere hardware proof.

1. C/Meson signal-path lane:
   - Validate VLC input layout masks, renderer selection, renderer role order,
     channel-map application, monitor downmix math, and telemetry publication.
2. SwiftPM GUI-core lane:
   - Validate pure VU data models, monitor meter bank source selection, publish
     gating, VU settings tray state, and diagnostics render-path services.
3. Smoke lane:
   - Exercise the repo-built plugin and GUI package through file/null backends,
     renderer control, equal-mono telemetry, and 5.1 smoke fixtures.
4. Extended playback lane:
   - Run repeated deterministic playback through file/null backends and classify
     failures into the public investigation categories.
5. Manual lane:
   - Leave subjective visual taste and physical output truth outside headless
     automation.

## Verification

- `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss`
  - Result: pass.
- `swift test --package-path extras/vlc2ss/vlc2ssgui`
  - Result: pass, 68 tests.
- `extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh`
  - Result: pass.
  - Note: this was run unsandboxed because the renderer-control smoke uses a
    local Unix socket that the managed sandbox rejects.
- Deprecated VLC 4 harness-only:
  `VLC2SS_BUILD_DIR="$PWD/build-v2" RUNS=25 LONG_RUNS=3 bash modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh`
  - Result: pass, 58/58 iterations.
  - Summary: deprecated VLC 4 harness artifact at
    `build-v2/vlc2ss-all-mono-meter-regression/20260610T062541Z/summary.md`

## Bug Findings

### 1. VLC Channel Map Looks Wrong

Headless status: fully testable.

Coverage:
- C tests assert auto renderer selection for mono, stereo, quad, 5.1 rear,
  5.1 side/middle, 7.1, and unsupported masks.
- C tests assert renderer role order for 5.1 and 7.1.
- C tests apply `vlc2ss_channelmap_Apply` against explicit source samples and
  expected destination channel identity.
- 5.1 smoke exercises real file-backend rendering.
- Extended playback regression would classify rendered-output mismatch as
  `channel_map_mismatch`.

Finding:
- Not reproduced in the current headless lanes. The tested masks and renderer
  role orders pass.

Residual risk:
- This does not prove every possible VLC layout or every future renderer JSON.

### 2. VU Visuals Look Wrong Or Hallucinated

Headless status: partially testable.

Coverage:
- Swift tests prove inactive, stale, no-provider, and placeholder telemetry do
  not create visible meter activity.
- Swift tests prove active telemetry is the only source of visible VU energy.
- Extended regression maps unexpected activity or unexpected silence to
  `fake_vu_activity`.

Finding:
- Fake/hallucinated VU activity is not reproduced in headless tests.

Manual remainder:
- Subjective visual style, glow, shape, and perceived prettiness remain manual
  visual review. Headless tests can prove signal truth, not taste.

### 3. Fix The VU Settings Tray

Headless status: fully testable for state/copy/defaults.

Coverage:
- Swift tests assert VU options start collapsed.
- Swift tests assert the header is title-only and has no accessory/status copy.
- Swift tests assert explanatory copy is not emitted by the settings model.
- Swift tests assert persisted slider values clamp through
  `VUMeterDisplaySettings`.

Finding:
- The settings tray model satisfies the bug-list constraints in headless tests.

Residual risk:
- Pixel-level SwiftUI layout and taste remain visual QA.

### 4. Fix Monitor VU

Headless status: fully testable for source truth.

Coverage:
- C tests validate monitor downmix behavior.
- C telemetry tests publish monitor channel count, downmix policy, and monitor
  stats.
- Swift tests assert the monitor meter bank reads only `snapshot.monitorLevels`,
  uses expected count `2`, and never falls back to production/output levels.
- Extended regression has a public `monitor_source_mismatch` category reserved
  for monitor-source failures.

Finding:
- Monitor VU source mismatch is not reproduced in headless tests.

Residual risk:
- This is preview/telemetry proof only. It does not claim physical monitor or
  Sonic Sphere audible output.

### 5. Fix VU Flicker

Headless status: testable for update churn and idle invalidation.

Coverage:
- Swift tests assert unchanged inactive snapshots do not publish merely because
  read clocks changed.
- Swift tests assert heartbeat-only churn does not publish a new meter frame.
- Swift tests assert real sequence/rendered-frame/level changes still publish.
- Extended regression has a public `meter_publish_churn` category reserved for
  churn failures.

Finding:
- Meter publish churn is not reproduced in headless tests.

Residual risk:
- Perceived animation smoothness still needs visible-app review.

### 6. Diagnostics Tab Is Laggy

Headless status: testable for default render-path cost.

Coverage:
- Swift tests build the default diagnostics overview without renderer inventory
  bundle generation.
- Swift tests bound log loading to warning/error suffixes.
- Swift tests prove full diagnostics bundle generation is explicit/on-demand
  and can include a synthetic 64-renderer inventory only when requested.

Finding:
- Default diagnostics render-cost bug is not reproduced in headless tests.

Residual risk:
- A live Instruments or visible-scroll profile can still be useful if the
  visible app feels slow, but the expensive text/bundle path is no longer on the
  default render path.

## Failure Classifications

The extended regression verifier normalizes failures into:

- `channel_map_mismatch`
- `wrong_renderer`
- `monitor_source_mismatch`
- `fake_vu_activity`
- `meter_publish_churn`
- `diagnostics_render_cost`
- `headless_playback_failure`
- `telemetry_stalled`
- `manual_visual_review_required`

The 2026-06-10 full run produced no failures.

## Overall Result

All bugs from `vlc2ss_buglist.md` now have an assigned headless investigation
lane. Every lane that can be automated headlessly passed. The remaining work is
manual visual review for subjective VU appearance and any physical CoreAudio,
Dante, or Sonic Sphere output proof.
