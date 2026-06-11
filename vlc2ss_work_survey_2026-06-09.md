# VLC2SS Work Survey: Completed And Remaining

Date: 2026-06-09
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## Survey Basis

This survey is based on the current checkout, local work-package documents,
PRDs, README files, git history, and the working tree state inspected on
2026-06-09.

Important caveat: the working tree is dirty. The survey therefore separates
validated or committed baseline work from newer uncommitted staging work.

Observed git state:

- Latest commits include:
  - `9c55d0eb65 aout: add vlc2ss active profile persistence`
  - `a08860de05 vlc2ss: prepare public repo state`
  - `8d270f7d1e vlc2ssgui: validate v0.1 monitor closure`
  - `b78eb7ab12 v0.1`
  - `03ce58ca7a aout: freeze vlc2ss telemetry path`
- `git diff --stat` reports 42 tracked files changed, with 3182 insertions and
  74 deletions.
- Untracked current-work files include a context zip and new CoreAudio,
  monitor-downmix, and route-test source/header files under
  `modules/audio_output/vlc2ss/`.

No build or smoke test was rerun for this survey. The validation facts below
come from the repo's current docs and prior recorded closure notes unless
called out as uncommitted current state.

## Work Completed

### 1. Project identity and governance

Completed:

- Software naming is now `VLC2SS` / `vlc2ss` / `vlc2ssgui`.
- `Sonic Sphere` is reserved for the physical sphere, hardware, venue, or
  deployment target.
- The real checkout path is
  `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`.
- Deprecated telemetry entrypoints remain as stubs:
  - `sonic_sphere_realtime_31ch_telemetry_codex_work_package.md`
  - `vlc2ss_realtime_31ch_telemetry_codex_work_package.md`
- The active telemetry work package is
  `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md`.

Remaining:

- Keep new docs and UI text aligned with the naming boundary.
- Do not revive deprecated `sonicsphere` software naming in future code or
  work packages.

### 2. Product direction and PRD alignment

Completed:

- `vlc2ss_vlc_system_prd.md` now frames v1 as expert-only, one-off,
  site-specific deployment.
- The deployment baseline is the current stable desktop VLC target,
  VLC 3.0.23. `/Applications/VLC.app` was verified on 2026-06-10 as VLC
  3.0.23.
- The local VLC 4.0.0-dev checkout, `build-v2`, and all VLC 4.x plugin
  artifacts are deprecated for install, packaging, and distribution.
- Signed packages, notarized installers, App Store distribution, and public
  self-service install are explicitly out of scope for v1.
- CoreAudio is the macOS real output backend family. Dante Virtual Soundcard,
  Loopback, BlackHole, aggregate devices, and physical interfaces are treated
  as selectable CoreAudio devices, not separate backend families.
- The dual-output model is now part of the PRDs:
  - Production Render Output: rendered 30.1 / 31 logical channels.
  - Monitor Output: separately routable stereo downmix, marked preview-only
    unless production is actually active.
- `vlc2ss_monitor_app_prd.md` marks the current Main / Settings / Diagnostics
  layout as the approved UI direction to extend rather than replace.

Remaining:

- Keep PRD acceptance criteria synchronized with code as CoreAudio and monitor
  routing move from staged capability checks to real device output.
- Preserve the local validation boundary: null/file tests and preview monitor
  meters are not hardware-output proof.

### 3. VLC audio-output plugin and renderer MVP

Completed:

- The `vlc2ss` VLC audio-output plugin exists in-tree.
- The module supports normal VLC audio-output lifecycle callbacks.
- Renderer assets are vendored under `modules/audio_output/vlc2ss/renderers`.
- Renderer loading, target topology loading, sparse rendering, channel mapping,
  bass handling, and conservative renderer selection are implemented.
- Null and raw file development backends exist.
- The first file-backend smoke generates deterministic 31-channel `FL32`
  output.
- Standard smoke scripts exist for first output, equal-mono, renderer-control,
  and 5.1 renderer/mismatch paths.
- The module README documents plugin layout, staged prefix install shape,
  renderer assets, runtime options, telemetry, and manual test commands.

Remaining:

- The local implementation history still includes a deprecated VLC 4.0.0-dev
  source tree, but that tree is legacy/dev-only for install purposes.
- A stable VLC 3.0.23-compatible build/port is required for the actual
  deployment baseline and `/Applications/VLC.app`.
- Plugin distribution must stay tied to the exact matching VLC/libvlc build and
  regenerated plugin cache.

### 4. Static SpatGRIS MBAP kernel package MVP

Completed:

- Static `.sskernel` package loader and validator exist.
- Kernel package hashing, manifest validation, VLC layout role validation, and
  matrix byte/finite-float checks exist.
- Helper tooling exists through
  `modules/audio_output/vlc2ss/tools/vlc2ss_kernel.py`.
- Static matrix rendering from trusted imported matrices is implemented.
- Documentation exists in `modules/audio_output/vlc2ss/SPATGRIS_MBAP_KERNEL.md`.

Remaining:

- Full SpatGRIS project XML parsing.
- Speaker setup normalization from real SpatGRIS XML.
- OSC canonicalization compatible with SpatGRIS source-position semantics.
- MBAP gain generation or a compatible extraction workflow with reference
  gain/audio fixtures.
- End-to-end parity checks against SpatGRIS reference gains or rendered audio.
- Licensing boundaries must remain explicit because SpatGRIS source is GPL and
  the VLC module is LGPL.

### 5. Real-time-safe 31-channel telemetry

Completed:

- `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md` is marked
  implemented locally with automated definition-of-done validation passing.
- The `equal_mono_31` renderer exists for deterministic hardware-free
  verification.
- VLC decoded PCM can enter the `vlc2ss` path, render to exactly 31 output
  channels, and publish telemetry.
- Shared-memory/file-backed telemetry provider discovery and stale-provider
  behavior are documented.
- `vlc2ss-telemetry-dump` exists and is documented.
- The local closure record names these validation gates:
  - `meson setup --reconfigure build-tests-v2`
  - deprecated VLC 4 harness-only: `meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play`
  - `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs`
  - `bash modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh`
  - `git diff --check`

Current evolution:

- The current docs/code have moved beyond the original telemetry v2 package
  into telemetry schema v5, including production/monitor route facts, dry-run
  backend diagnostics, and Monitor L/R preview levels.

Remaining:

- Finalize schema-version compatibility before shipping the app and plugin as
  separately updated components.
- Continue treating raw peak/RMS telemetry as simple activity bars, not LUFS,
  true-peak, VU, PPM, or production metering.

### 6. Standalone `vlc2ssgui` / VLC2SS Control app

Completed:

- `vlc2ssgui_codex_work_package.md` is marked
  `v0.1 locally validated; Slice 7 complete`.
- The app exists under `extras/vlc2ss/vlc2ssgui`.
- Implemented package slices:
  - Slice 1: app scaffold and no-provider UI.
  - Slice 2: C telemetry bridge.
  - Slice 3: Main dashboard.
  - Slice 4: Settings renderer inventory.
  - Slice 5: Diagnostics and copy bundle.
  - Slice 6: minimal renderer-mode control channel.
  - Slice 7: packaging, README, and smoke checklist.
- The documented headless checklist covers Swift tests, deterministic app
  bundle creation, file-backend output, `equal_mono_31` telemetry,
  renderer-mode control, and 5.1 renderer/mismatch smokes.
- Manual no-provider GUI validation is documented, including idle CPU cleanup.

Remaining:

- Extend the approved Main / Settings / Diagnostics layout for production and
  monitor routes without redesigning the shell.
- Keep visual validation current after the uncommitted Settings and route UI
  work lands.
- Maintain tests for profile validation, route controls, telemetry conversion,
  diagnostics copy, and stale/no-provider states.

### 7. Active profile, route ownership, and control surface

Completed or committed baseline:

- Active profile persistence has a committed baseline.
- The plugin reads profile configuration at startup.
- Renderer mode can be controlled through the provider-local Unix socket.
- `reload_active_profile` and `restart_output_if_required` are documented as
  separate control actions.

Uncommitted current state:

- The active profile now models production CoreAudio device identity, production
  channel range, monitor enable state, monitor CoreAudio device identity,
  monitor channel range, monitor downmix policy, and route-policy flags.
- Settings exposes profile editing, route probes, route-test controls, and
  backend diagnostics according to the current README.
- The plugin-side control socket now documents these read-only or guarded
  commands:
  - `route_test <target>`
  - `probe_production_route`
  - `probe_monitor_route`
  - `backend_diagnostics`

Remaining:

- Convert the current uncommitted route/profile/control work into a clean
  validated commit, or split it into smaller commits if that is safer.
- Ensure every control action remains outside the realtime audio callback.

### 8. CoreAudio production-output staging

Uncommitted current state:

- New CoreAudio-related files are present but untracked.
- Current docs describe read-only CoreAudio route probes for device identity,
  channel capacity, stream-buffer facts, nominal sample-rate agreement, and
  profile range readiness.
- The planned real output path is fail-closed.
- With the explicit CoreAudio output gate off, ready probes still fail as
  `coreaudio_output_disabled`.
- With the gate on, the current path still reports
  `coreaudio_writer_not_implemented`.
- A dry-run CoreAudio writer contract, interleaved FL32 adapter description,
  guarded runtime, dry-run callback validator, and circular handoff buffer are
  staged.
- Telemetry schema v5 exposes dry-run handoff readiness, capacity/available
  frames, write/read counts, callback counts, accepted/rejected frames, and
  overrun/underrun totals.

Remaining:

- Implement real CoreAudio stream opening/start/stop.
- Connect the producer/callback handoff to a physical CoreAudio output stream.
- Preserve fail-closed behavior for wrong device, wrong channel count, wrong
  sample rate, or unproven route identity.
- Add controlled tests for callback pacing, underrun/overrun behavior, and
  stream shutdown.
- Do not open or write the user's real system output route without explicit
  approval and site-specific test conditions.

## Work Remaining By Priority

### Immediate repo hygiene

1. Decide whether the untracked `VLC2SS-ChatGPT-project-context-2026-06-09.zip`
   belongs in the repo.
2. Review and split the current dirty worktree into understandable commits.
3. Rerun validation before any commit:
   - deprecated VLC 4 harness-only: `meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play`
   - `meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs`
   - `extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh`
   - `git diff --check`
4. Update work-package status text if the CoreAudio staging work is accepted as
   a new completed slice.

### Production audio path

1. Real CoreAudio multichannel stream start.
2. Real callback/device write path.
3. Device UID/name persistence and verification against the actual device.
4. Sample-rate and stream-format failure handling.
5. Physical proof fields that only flip after real output succeeds.
6. Route/channel walk for outputs 1 through 31.
7. Separate monitor output backend if Monitor Output is to become physical
   confidence output rather than telemetry-only preview.

### Stable VLC deployment

1. Build or port against the stable VLC 3.0.23-compatible target.
2. Package the plugin with the matching VLC build/app.
3. Regenerate plugin cache with the matching `vlc-cache-gen`.
4. Install renderer/kernel assets in the matching package-data layout.
5. Document a repeatable expert deployment runbook.
6. Validate that no VLC 4.x-built plugin is copied into a 3.0.x app.

### Site and hardware acceptance

1. Test against Dante Virtual Soundcard or the selected CoreAudio output device.
2. Run low-level route tests for production outputs 1-31.
3. Verify sub/LFE output separately.
4. Verify monitor L/R output separately if a physical monitor route is enabled.
5. Confirm output ordering at the actual Sonic Sphere route.
6. Run longer A/V sync and stability checks.
7. Save deployment notes for the machine, device UIDs, channel ranges, renderer
   or kernel package, and smoke evidence.

### MBAP and renderer expansion

1. Build full SpatGRIS source-project extraction without copying GPL code into
   the VLC module.
2. Add real fixtures for MBAP gain parity.
3. Decide whether runtime MBAP gain generation belongs in the VLC module or in
   an offline packaging/extraction lane.
4. Add role-map override support only if needed and explicitly tested.

### GUI refinement

1. Keep the app shell fixed: top tabs plus left operator rail.
2. Keep Settings and Diagnostics trays collapsed by default.
3. Preserve the approved Main / Settings / Diagnostics layout.
4. Add or update tests for route probes, backend diagnostics, monitor preview,
   profile validation, and Apply / Restart behavior.
5. Refresh manual screenshots or visual checks after the current uncommitted
   Settings route UI work is accepted.

## Current Work-Package Status

| File | Status in survey |
| --- | --- |
| `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md` | Current telemetry package. Marked implemented locally with automated definition-of-done validation passing. |
| `vlc2ssgui_codex_work_package.md` | GUI package. Marked v0.1 locally validated with Slice 7 complete. |
| `vlc2ss_prd_update_codex_work_package.md` | Documentation-only package. Requested PRD changes appear present in the current PRDs, but this survey did not update the package status. |
| `vlc2ss_vlc_aout_codex_work_package.md` | Historical implementation-ready plugin package and detailed reference. Much of the MVP appears implemented, but it is no longer the only status source. |
| `vlc2ss_spatgris_mbap_kernel_codex_spec.md` | Detailed future-facing MBAP/kernel spec. Static package MVP exists; full MBAP generation remains. |
| `sonic_sphere_realtime_31ch_telemetry_codex_work_package.md` | Deprecated entrypoint. Do not use for current work. |
| `vlc2ss_realtime_31ch_telemetry_codex_work_package.md` | Deprecated entrypoint. Do not use for current work. |

## Recommended Next Slice

The next useful slice is not a new feature. It should be a stabilization slice
for the current dirty CoreAudio and dual-route staging work:

1. Review untracked CoreAudio/monitor/route files.
2. Run the C and Swift validation suite.
3. Fix any failures.
4. Update status docs to reflect the exact proven state.
5. Commit the accepted staging work as one or more narrow commits.

After that, the next engineering slice should target the smallest real
CoreAudio production-output proof that still stays fail-closed and does not
change the user's actual system audio route without explicit approval.
