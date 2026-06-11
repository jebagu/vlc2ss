# Codex Work Package: VLC2SS CoreAudio Production Output And Stable VLC Deployment

Date: 2026-06-09
Owner: Codex
Status: implementation-ready work package; not executed in this turn
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## 0. Purpose

Turn the current VLC2SS development proof into a validated production-output
path and an expert deployable VLC build, while first cleaning up the current
dirty worktree.

This package covers three major lanes:

1. Immediate repo hygiene and validation.
2. Real CoreAudio production and optional physical monitor-output paths.
3. Stable VLC 3.0.23-compatible deployment and packaging.

It also formalizes the temporary renderer source: use Orbisonic renderers until
VLC2SS-native renderers are created.

Temporary renderer source:

```text
https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers
```

Implementation must pin the exact upstream commit used for any renderer import
or refresh. Do not treat `main` as immutable provenance.

## 1. Current Starting State

The repo currently has a dirty working tree. Before production-output work
continues, the existing changes must be reviewed, validated, and split into
understandable commits.

Known current state from repo docs and `git status`:

- VLC2SS plugin code exists in a local VLC 4.0.0-dev checkout, but that
  checkout and any VLC 4.x build output are deprecated for install, packaging,
  and distribution.
- `vlc2ssgui` exists and has a validated v0.1 monitor/control baseline.
- Telemetry has advanced to schema v6 in current docs/code.
- CoreAudio route probes, guarded stream start, and bounded producer/callback
  handoff writes are staged behind the explicit output gate.
- The normal CoreAudio backend remains fail-closed unless the selected device,
  route range, sample rate, and format facts are proven.
- Null/file backend tests are development proof only.
- Real Sonic Sphere hardware, Dante Virtual Soundcard, and site output remain
  unvalidated.

Previously untracked project-context zip was intentionally deleted; refreshed
VLC2SSGUI asset files were committed in the icon refresh slice.
- `modules/audio_output/vlc2ss/tools/run_all_mono_meter_regression.sh`
- `modules/audio_output/vlc2ss/tools/verify_all_mono_meter_regression.py`
- CoreAudio, monitor-downmix, and route-test source/header files under
  `modules/audio_output/vlc2ss/`
- Current local survey/plan docs

Do not assume untracked files belong in the repo just because they exist.

## 2. Non-Negotiable Boundaries

- Do not delete or discard dirty-tree changes unless the user explicitly
  approves the exact deletion.
- Do not stage the context zip unless the user explicitly says it belongs in the
  repository.
- Do not copy a 4.x-built plugin into a VLC 3.0.x app.
- Do not use `build-v2` or any other VLC 4.x artifact as the source for
  `/Applications/VLC.app`.
- Do not patch `/Applications/VLC.app`.
- Do not alter the user's system audio output.
- Do not open or write a real CoreAudio stream without an explicit test target
  and user approval.
- Do not claim Sonic Sphere hardware proof from null/file/backend-dry-run tests.
- Do not put UI, JSON parsing, file scanning, device probing, blocking waits, or
  allocation into the realtime `Play()` callback.
- Do not replace the approved `vlc2ssgui` Main / Settings / Diagnostics shell.
- Do not fork renderer math without recording provenance and tests.

## 3. Renderer Source Rule

Until VLC2SS-native renderers are created, use the Orbisonic renderer tree:

```text
https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers
```

Required renderer provenance behavior:

1. Fetch or inspect the upstream repository only in a renderer-refresh slice.
2. Resolve `main` to an exact commit hash before copying files.
3. Record the upstream URL and commit hash in a repo-local provenance file, such
   as `modules/audio_output/vlc2ss/renderers/PROVENANCE.md`.
4. Preserve the current renderer directory conventions:
   - `<renderer-id>/<renderer-id>.renderer.json`
   - `<renderer-id>/<renderer-id>.renderer.md`
   - optional SpatGRIS speaker setup XML
   - shared target file such as `sphere-fey-30.1.json`
5. Do not modify imported renderer JSON silently. If normalization is needed,
   write a deterministic import script and record the transformed fields.
6. Validate imported renderers with existing renderer-loader tests before any
   production-output work depends on them.

Expected temporary upstream renderer families include the existing Orbisonic
layouts already represented locally, such as mono, stereo, quad, 5.1, 7.1,
5.1.2, 5.1.4, 7.1.2, 7.1.4, 9.1.4, 9.1.6, Auro layouts, binaural narrow, and
Harmony Bloom.

## 4. Implementation Slices

### Slice 0: Worktree Inventory And Safety Decision

Goal: decide what the current dirty tree contains before staging anything.

Steps:

1. Run `git status --short`.
2. Run `git diff --stat`.
3. Inspect untracked files by path and purpose.
4. Decide whether `VLC2SS-ChatGPT-project-context-2026-06-09.zip` belongs in
   the repo.
5. If the zip does not belong in the repo, leave it untracked and exclude it
   from all commits. Do not delete it without explicit approval.
6. Group dirty files into logical buckets:
   - headless all-mono meter regression
   - CoreAudio route probes and writer staging
   - active profile / control socket / route test
   - GUI Settings / Diagnostics surfaces
   - docs and PRD status
   - unrelated or accidental changes

Acceptance:

- A short inventory note lists every dirty or untracked path group.
- The zip has an explicit keep/exclude decision.
- No files are staged yet.

### Slice 1: Current Staging Validation

Goal: prove the current dirty tree is either valid enough to split into commits
or identify the exact failures before deeper production-output work.

Deprecated VLC 4 harness-only commands before any commit:

These commands exercise the repo's legacy VLC 4.x `build-v2` development
harness only. They are useful as historical regression coverage for the dirty
tree, but they are deprecated for install, packaging, distribution, and stable
VLC acceptance. They do not replace the later VLC 3.0.23-compatible build gate.

```sh
meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
git diff --check
```

If the headless all-mono meter regression scripts are accepted into scope, also
plan to run the new regression command after its implementation is reviewed.

Acceptance:

- Every required command passes, or failures are recorded with exact command,
  exit status, and first relevant error.
- No production CoreAudio stream is opened.
- No system audio route is changed.

### Slice 2: Commit Split And Status Docs

Goal: split the accepted dirty work into narrow commits that can be reviewed.

Suggested commit groups:

1. Headless all-mono meter regression scripts and fixture support.
2. Active profile / route contract / control socket expansion.
3. CoreAudio probe and dry-run writer staging.
4. GUI Settings / Diagnostics surfaces for routes, probes, and backend
   diagnostics.
5. Documentation and PRD status updates.

Status-doc update rules:

- If CoreAudio staging work is accepted and validated, update the relevant
  work-package or PRD status text to say exactly what is complete.
- Do not mark real CoreAudio output complete until a real stream opens and the
  route proof gates pass.
- Keep "physical proof" wording reserved for actual output validation, not
  capability probes or dry-run handoff tests.

Acceptance:

- Commits are narrow and named by behavior.
- The context zip is not staged unless explicitly accepted.
- Docs match implemented proof without overstating site/hardware validation.

### Slice 3: Renderer Provenance Refresh

Goal: make renderer provenance auditable before stable deployment depends on
the renderer pack.

Steps:

1. Inspect current local renderer tree.
2. Inspect or fetch the temporary upstream renderer tree from:
   `https://github.com/Sonic-Sphere/Orbisonic/tree/main/renderers`
3. Pin the upstream commit hash used.
4. Compare local renderer IDs against upstream renderer IDs.
5. Preserve local changes only if they are intentional and documented.
6. Add or update `modules/audio_output/vlc2ss/renderers/PROVENANCE.md`.
7. Run renderer-loader and smoke tests that prove the imported renderers still
   load.

Acceptance:

- Renderer source URL and commit hash are recorded.
- Differences between local and upstream renderers are listed.
- Renderer pack remains loadable by VLC2SS.
- `sphere-fey-30.1.json` remains the target topology until replaced.

### Slice 4: Real CoreAudio Stream Start

Goal: implement the first real CoreAudio multichannel stream open/start path
behind explicit safeguards.

Requirements:

- Use selected device UID/name from the active profile or explicit config.
- Verify actual selected CoreAudio device identity before stream open.
- Verify output channel capacity covers the configured production range.
- Verify sample rate and stream format are compatible before stream start.
- Fail closed before start if any identity, channel, sample-rate, or format fact
  cannot be proven.
- Keep `--vlc2ss-enable-coreaudio-output=false` as the default.
- Require explicit opt-in for a real CoreAudio stream.

Acceptance:

- With CoreAudio output disabled, backend still fails as
  `coreaudio_output_disabled`.
- With CoreAudio output enabled but invalid device/range, backend fails clearly
  before stream open.
- With a valid approved test device/range, backend can open/start/stop the
  stream without writing invalid channel counts.
- Telemetry reports stream-open state separately from physical route proof.

Human gate:

- Before any real stream test, the user must approve the target device and
  channel range.

### Slice 5: Real Callback And Device Write Path

Goal: connect rendered VLC2SS frames to the CoreAudio callback through the
preallocated handoff path.

Requirements:

- Use the existing dry-run handoff model as the basis.
- Keep producer writes bounded.
- Keep callback reads bounded.
- No allocation, logging, file I/O, JSON, device probing, or blocking waits in
  the callback.
- Track underrun and overrun counters.
- Surface write/read/callback counters through backend diagnostics and telemetry.
- On stop, drain or discard predictably and shut down the stream cleanly.

Acceptance:

- File/null backends remain unaffected.
- CoreAudio backend writes only when explicit output gate is enabled.
- Callback count advances during real stream operation.
- Accepted/rejected frame counts are coherent.
- Underruns/overruns are visible and do not silently become "physical proof."

### Slice 6: Device Persistence And Verification

Goal: make selected production device identity durable and auditably verified.

Status: implemented. Active profiles already persist the production UID and
name snapshot; this slice added missing/ambiguous UID failures, selected-vs-
actual name diagnostics, schema v6 telemetry fields, control-socket backend
diagnostic fields, GUI bridge parsing, diagnostics bundle output, and fail-
closed log detail. Validated with:

```sh
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
swift test
```

Requirements:

- Persist production device UID and name snapshot in active profile.
- On startup, match by UID first.
- Treat name as diagnostic snapshot, not primary identity.
- Fail clearly if UID is missing, ambiguous, or no longer present.
- Store actual device facts in telemetry/diagnostics:
  - selected UID
  - name snapshot
  - actual current name
  - channel capacity
  - configured output channel range
  - nominal sample rate
  - stream format facts

Acceptance:

- Changed/missing devices fail before playback starts.
- The GUI can display requested vs actual device facts.
- Logs and diagnostics point to the exact mismatch.

### Slice 7: Physical Proof Fields And Route Walk

Goal: separate "stream opened" from "route/channel proof passed."

Status: implemented for the non-physical proof envelope. Route tests now expose
target, expected route, channel index/range, start/stop timestamps, result,
low-level flag, operator-gate status, and physical proof state through the
control socket and GUI parser. The implementation does not synthesize tones or
open a route-walk stream; `physical_proof` remains false without explicit
approved site validation. Validated with:

```sh
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
swift test
```

Requirements:

- `stream_open` means CoreAudio stream opened and callback is running.
- `physical_proof` must remain false until a route/channel walk or equivalent
  physical/site validation gate passes.
- Route test targets:
  - production output 1 through 31
  - all spatial outputs at low level
  - sub/LFE only
  - monitor L/R if a physical monitor backend exists
- Route test must identify target, channel index, expected route, start time,
  stop time, and result.
- Route test output must be low-level and explicitly operator-gated.

Acceptance:

- Route walk can address outputs 1-31.
- Sub/LFE output 31 is tested separately.
- Physical proof fields only flip after approved route validation.
- Null/file/CoreAudio dry-run tests never set physical proof true.

Human gate:

- Real route walk requires explicit user approval and a known safe playback
  level/device target.

### Slice 8: Optional Physical Monitor Output Backend

Goal: make Monitor Output a physical confidence route only if product direction
requires it now.

Status: explicitly deferred as preview-only telemetry. The active profile still
stores independent monitor device/range/downmix settings and rejects overlapping
same-device production/monitor ranges. This slice makes the deferral visible:
telemetry reports `disabled` when monitor output is off and `preview-only` when
enabled, while `monitor_lr` route tests return either `monitor_disabled` or
`monitor_preview_only_no_physical_backend`. No physical monitor stream is opened
without product direction and an approved safe monitor target. Validated with:

```sh
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
swift test
```

Requirements:

- Monitor Output remains preview-only until this slice exists.
- Monitor route is independently selected from Production Render Output.
- Monitor can use a separate CoreAudio device or non-overlapping same-device
  channel range.
- Monitor failure must not silently stop healthy production output.
- Production failure must not be hidden by monitor activity.
- Monitor mute and route state must be visible in telemetry/GUI.

Acceptance:

- Monitor L/R can be physically routed when enabled.
- Preview-only state remains clear when production is not active/proven.
- Production and monitor ranges cannot overlap on the same device.

### Slice 9: Stable VLC 3.0.23 Compatibility Build

Status: source/API smoke completed on 2026-06-11. The installed app bundle and
VideoLAN `last/` source index identify VLC 3.0.23 as the stable desktop
baseline. The repo has a stable-baseline verifier, the legacy prefix installer
fails closed on this `4.0.0-dev` checkout by default, and
`scripts/smoke-stable-vlc3-source.sh --source /path/to/vlc-3.0.23` compiles
the VLC2SS plugin sources plus `vlc2ss-telemetry-dump.c` and
`vlc2ss-headless-play.c` against VLC 3.0.23 headers. The local source smoke
used `vlc-3.0.23.tar.xz` with sha256
`e891cae6aa3ccda69bf94173d5105cbc55c7a7d9b1d21b9b21666e69eff3e7e0`.

Limit: this is not yet a linked VLC 3 plugin/app package build. Slice 10 must
produce the package layout from the matching stable tree, regenerate plugin
cache with the matching `vlc-cache-gen`, and run packaged null/file smoke.

Goal: move from legacy VLC 4.x development proof to the stable desktop VLC deployment
baseline.

Requirements:

- Target stable desktop VLC baseline is VLC 3.0.23 unless VideoLAN has
  published a newer stable desktop release and docs are updated first.
- Build or port VLC2SS against the matching VLC source/API/ABI.
- Use the installed `/Applications/VLC.app` only after verifying it is the
  stable VLC 3.0.23 target or a documented newer stable target.
- Do not copy a VLC 4.x plugin into a 3.0.x app.
- Record any API/ABI differences found during porting.

Acceptance:

- `vlc2ss` plugin builds against the stable target.
- Helper tools needed for telemetry/deployment build against the same tree.
- Focused smoke tests pass in the stable-target build.
- Docs identify exact VLC source/build used.

### Slice 10: Expert Deployment Package Layout

Status: app-overlay package layout completed on 2026-06-11. The repo now has
`scripts/build-stable-vlc3-package.sh --source /path/to/vlc-3.0.23`, which
verifies the stable app/source baseline, builds a VLC 3 module-entry
`libvlc2ss_plugin.dylib` (`_vlc_entry__3_0_0f`) from local VLC2SS sources,
rejects a deprecated VLC 4 module entry, stages the plugin, renderer pack, Lua
extension, and `vlc2ss-telemetry-dump` into an app-overlay layout, writes a
manifest with plugin and renderer provenance hashes, and runs local null/file
smokes through the matching stable `/Applications/VLC.app`. The local file
smoke wrote 5,949,520 bytes: 47,980 frames of 31-channel `FL32`, frame-aligned
and within the stable VLC3 near-one-second fixture tolerance.

Limit: the official macOS VLC 3.0.23 app bundle on this machine does not ship
`vlc-cache-gen`. The package builder supports `--cache-gen` and
`--require-cache`, and the fail-closed `--require-cache` path was tested, but
this slice did not produce a `plugins.dat` from a matching cache generator.
Installer/release work must supply a matching `vlc-cache-gen` or keep cache
regeneration as a hard gate.

Goal: produce a repeatable expert install shape for the matching VLC build/app.

Requirements:

- Package plugin with matching VLC build/app.
- Place plugin in the correct VLC plugin directory.
- Install renderer/kernel assets in the package-data layout.
- Include `vlc2ss-telemetry-dump` if the deployment expects GUI/CLI telemetry.
- Include `vlc2ssgui` or document its matching build.
- Regenerate plugin cache with the matching `vlc-cache-gen`.
- Add a guard/check that rejects obvious VLC 4.x plugin into 3.0.x app
  mismatch.

Acceptance:

- Package layout is documented.
- Plugin cache regeneration is documented and tested.
- A local null/file smoke succeeds from the packaged layout.
- Renderer pack provenance is included.

### Slice 11: Expert Deployment Runbook

Status: completed on 2026-06-11. The repo now has
`doc/vlc2ss-stable-deployment-runbook.md`, covering stable VLC 3.0.23
baseline proof, renderer provenance, plugin placement, matching
`vlc-cache-gen` cache gate, renderer/kernel asset placement, active profile
creation, null/file smoke proof, CoreAudio probe expectations, production
stream smoke boundaries, route/channel walk evidence, monitor-output
validation boundaries, evidence files, rollback, and stop conditions. The
runbook explicitly separates local null/file proof from Sonic Sphere or
hardware acceptance.

Goal: document exactly how a developer/audio engineer/site technician deploys
and validates VLC2SS.

Runbook must include:

1. Build/source baseline.
2. Renderer provenance.
3. Plugin placement.
4. Plugin cache regeneration.
5. Renderer/kernel asset placement.
6. Active profile creation.
7. Null backend smoke.
8. File backend smoke.
9. CoreAudio device probe.
10. Production stream smoke.
11. Route/channel walk.
12. Monitor output validation if enabled.
13. Evidence files to save.
14. Rollback instructions.

Acceptance:

- A fresh technical operator can follow the runbook without reading source code.
- Every validation step says what it proves and what it does not prove.
- Hardware/Sonic Sphere acceptance remains separate from local null/file proof.

## 5. Required Validation Commands

Before any commit in this package, run the available local regression gates.
The `build-v2` command below is deprecated VLC 4 harness-only coverage. It must
not be used as install, packaging, distribution, or stable VLC 3.0.23
acceptance.

```sh
meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
git diff --check
```

Additional validation after renderer provenance work:

The `build-v2` command below is also deprecated VLC 4 harness-only coverage.

```sh
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
VLC2SS_BUILD_DIR="$PWD/build-v2" bash modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh
```

Additional validation after physical CoreAudio work must be defined with the
approved target device. Do not invent or run a physical-output command without
that approval.

## 6. Definition Of Done

This work package is complete when:

1. Dirty tree has been reviewed and split into understandable commits.
2. The context zip has an explicit include/exclude decision.
3. Required validation commands pass before each commit.
4. Accepted CoreAudio staging work is marked as completed in status docs without
   overstating physical proof.
5. Renderer pack provenance points to the Orbisonic URL and exact upstream
   commit used.
6. Real CoreAudio stream start works only behind explicit output gate.
7. Real callback/device write path is implemented with bounded handoff.
8. Device UID/name persistence and verification fail clearly on mismatch.
9. Sample-rate and stream-format mismatches fail before playback starts.
10. Physical proof fields remain false until route validation passes.
11. Route/channel walk supports outputs 1-31.
12. Optional physical monitor output is either implemented and validated or
    explicitly deferred as preview-only telemetry.
13. VLC2SS builds against the stable VLC 3.0.23-compatible baseline or a newer
    documented stable replacement.
14. Plugin packaging uses the matching VLC build/app and matching
    `vlc-cache-gen`.
15. Renderer/kernel assets install into the matching package-data layout.
16. Expert deployment runbook exists and separates local proof from site proof.
17. There is no path that copies a VLC 4.x plugin into a 3.0.x VLC app.

## 7. Stop Conditions

Stop and report instead of pushing forward if:

- A required validation command fails and the failure is not understood.
- The current dirty tree contains unrelated user changes that cannot be safely
  separated.
- Renderer provenance cannot be pinned to an exact upstream commit.
- CoreAudio device identity cannot be proven before stream start.
- CoreAudio output would require changing the user's system audio route.
- Any test would write to physical output without explicit approval.
- Stable VLC API/ABI differences require a larger port than this package
  assumed.
- Documentation would have to claim hardware proof that has not occurred.

## 8. Suggested Commit Sequence

Use narrow commits. Suggested order:

1. `docs: add vlc2ss coreaudio deployment work package`
2. `test: add vlc2ss headless all-mono meter regression`
3. `aout: validate vlc2ss active profile route staging`
4. `aout: stage coreaudio route probes and dry-run writer`
5. `gui: expose vlc2ss route and backend diagnostics`
6. `docs: record vlc2ss renderer provenance`
7. `aout: implement guarded coreaudio stream start`
8. `aout: connect coreaudio callback write path`
9. `aout: add vlc2ss route walk proof gates`
10. `build: add stable vlc2ss deployment package layout`
11. `docs: add vlc2ss expert deployment runbook`

Adjust commit boundaries to match actual diff ownership after Slice 0
inventory.
