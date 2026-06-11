# Codex Work Package: VLC2SS Stabilization, Open Bug Fixes, And Monitor Audio Completion

Date: 2026-06-10
Owner: Codex
Status: implementation-ready work package; not executed in this turn
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## 0. Purpose

Execute the next practical VLC2SS work after the completed PRD and
`vlc2ssgui` Slice 7 baseline.

This package covers three linked lanes:

1. Stabilize the current dirty CoreAudio, dual-route, GUI, and status-doc work.
2. Fix the currently tracked operator-surface bugs around channel-map truth,
   VU truth, VU flicker, and Diagnostics lag.
3. Finish Monitor Audio enough that Monitor Output has a real, testable source
   model, visible GUI state, diagnostics, and clear proof boundaries.

This package does not claim Sonic Sphere hardware proof. It prepares the repo
for the later CoreAudio production-output and site-route work package by making
the current staging state coherent, committed, and honest.

## 1. Source Documents

Read these before coding:

- `AGENTS.md`
- `vlc2ss_vlc_system_prd.md`
- `vlc2ss_monitor_app_prd.md`
- `vlc2ssgui_codex_work_package.md`
- `vlc2ss_work_survey_2026-06-09.md`
- `vlc2ss_buglist.md`
- `vlc2ss_coreaudio_production_deployment_codex_work_package.md`
- `modules/audio_output/vlc2ss/README.md`
- `extras/vlc2ss/vlc2ssgui/README.md`

Use the current source tree as implementation truth after those documents are
read. If docs and source disagree, fix the docs only after verifying the source
behavior.

## 2. Non-Negotiable Boundaries

- Do not delete, reset, or discard dirty worktree changes unless the user
  explicitly approves the exact path and action.
- Do not stage `VLC2SS-ChatGPT-project-context-2026-06-09.zip` unless the user
  explicitly says it belongs in the repository.
- Do not copy a VLC 4.x-built plugin into VLC 3.0.x.
- Do not patch `/Applications/VLC.app`.
- Do not alter the user's system audio output.
- Do not open or write a real CoreAudio stream without explicit user approval
  of the target device and channel range.
- Do not claim physical Sonic Sphere, Dante, or hardware proof from null,
  file, dry-run, GUI, or monitor-preview tests.
- Do not put UI, JSON parsing, file scanning, device probing, blocking waits,
  logging, allocation, or control-channel waiting into the realtime `Play()`
  callback.
- Do not replace the approved `vlc2ssgui` Main / Settings / Diagnostics shell.
- Do not invent meter activity. Visible meters must come from actual telemetry,
  fixture data clearly labeled as fixture, or no signal at all.
- Do not treat Monitor Output as Production Output proof.
- Do not silently fall back from Production Output to Monitor Output.

## 3. Definitions

- `Production Render Output`: the rendered 30.1 / 31-channel VLC2SS output
  intended for Sonic Sphere routing.
- `Monitor Output`: an independently modeled stereo confidence/preview route.
  It is preview-only unless production output is active and separately proven.
- `Monitor Audio`: the monitor route's source selection, downmix policy,
  telemetry fields, GUI display, diagnostics, and tests. It may later feed a
  physical CoreAudio L/R route, but this package does not require real device
  writing unless explicitly approved.
- `VU`: a visual signal activity surface backed by current telemetry fields.
  It is not LUFS, dBTP, PPM, VU-standard ballistics, or production metering.

## 4. Required Validation Commands

Before any commit in this package, run the available regression gates. The
`build-v2` command below is deprecated VLC 4 harness-only coverage. It must not
be used as install, packaging, distribution, or stable VLC 3.0.23 acceptance.

```sh
meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
git diff --check
```

If this package accepts all-mono meter regression scripts into scope, also run
the matching regression command documented by those scripts.

If a command fails, stop the commit plan and record:

- exact command
- exit status
- first relevant error
- whether the failure is pre-existing, caused by this package, or unknown

Do not proceed to physical-output validation from this package without a new
explicit user approval gate.

## 5. Implementation Slices

### Slice 0: Dirty Worktree Inventory And Safety Decision

Goal: know exactly what exists before staging or changing it.

Steps:

1. Run `git status --short`.
2. Run `git diff --stat`.
3. Inspect untracked files by path and purpose.
4. Group dirty files into:
   - all-mono meter regression
   - CoreAudio route probes and writer staging
   - monitor-downmix / Monitor Audio
   - active profile / route contract / control socket
   - route-test UI
   - GUI Settings / Diagnostics changes
   - docs and PRD status updates
   - context zip
   - unrelated or accidental changes
5. Decide whether the context zip is excluded or intentionally included. The
   default is exclude unless the user explicitly accepts it.

Acceptance:

- Inventory note lists every dirty or untracked path group.
- The context zip has an explicit include/exclude decision.
- No files are staged.
- No destructive cleanup is performed.

### Slice 1: Current Staging Validation And Commit Split

Goal: turn accepted current staging into coherent commits.

Steps:

1. Run the required validation commands.
2. Fix only failures required to make the accepted staging coherent.
3. Split accepted work into narrow commits by behavior.
4. Suggested commit groups:
   - all-mono meter regression and fixture support
   - active profile / route contract / control socket expansion
   - CoreAudio probe and dry-run writer staging
   - Monitor Audio source/downmix/telemetry staging
   - GUI Settings / Diagnostics route surfaces
   - docs and PRD status updates
5. Update status docs only for validated behavior.

Acceptance:

- Accepted dirty work is either committed in narrow groups or explicitly left
  uncommitted with a reason.
- Validation results are recorded.
- CoreAudio real output remains unclaimed.
- Physical proof remains unclaimed.

### Slice 2: Channel-Map And VU Truth Fixes

Goal: fix the highest-risk open bugs where the GUI may imply the wrong signal
truth.

Inputs:

- `vlc2ss_buglist.md` items 1, 2, 3, 4, and 5.

Requirements:

- Validate decoded input layout, renderer input role order, renderer output
  order, and production patch order against source and tests.
- Do not trust compact VLC layout names as proof of channel order.
- Ensure all visible VU activity is backed by actual telemetry or explicitly
  labeled fixture state.
- Remove placeholder, synthetic, decorative, or hallucinated meter motion.
- Keep Settings tray headers title-only and collapsed by default unless the
  slice intentionally opens one.
- Verify Monitor VU levels come from Monitor Audio state, not production meters
  or placeholder values.
- Stabilize meter update cadence so unchanged or quiet telemetry does not
  flicker.
- Keep idle rendering cheap; do not restore always-on invalidation for unchanged
  snapshots.

Acceptance:

- Channel order is documented or asserted at the plugin/renderer boundary.
- GUI labels make source and proof boundary clear.
- No visible meter moves without telemetry or labeled fixture input.
- VU Settings tray follows the Orbisonic-family GUI rules.
- Monitor VU source is separate from production VU source.
- Flicker is reduced without hiding real telemetry movement.

### Slice 3: Diagnostics Responsiveness Fix

Goal: make Diagnostics usable while telemetry is active.

Inputs:

- `vlc2ss_buglist.md` item 6.

Requirements:

- Profile or inspect Diagnostics update paths.
- Move expensive diagnostics gathering, formatting, device probing, or bundle
  generation off the main UI path where needed.
- Avoid rebuilding large diagnostic text every telemetry tick if the underlying
  state has not changed.
- Keep copy diagnostics explicit; generating a full copy bundle on button press
  is acceptable, but it must not make ordinary tab updates laggy.
- Do not remove required diagnostic facts to hide cost.

Acceptance:

- Diagnostics tab remains responsive during active telemetry.
- Copy diagnostics still includes telemetry, renderer inventory, route facts,
  unavailable-field notes, and app/build context where available.
- Tests cover deterministic diagnostics output or throttling behavior where
  practical.

### Slice 4: Monitor Audio Source Contract

Goal: define exactly what Monitor Audio means in code before finishing UI.

Requirements:

- Define Monitor Audio source options supported now:
  - preview from rendered production output downmix
  - disabled
  - fixture/test source if present, clearly labeled as fixture
- Define current monitor downmix policy in one place.
- Ensure Monitor Audio state can represent:
  - disabled
  - preview active
  - preview stale
  - preview failed
  - unavailable because production source is unavailable
  - physical monitor output not implemented
- Preserve the rule that Monitor Output is not production proof.
- Do not require audio to pass through `vlc2ssgui`.
- Do not put downmix work in the GUI if the plugin/backend owns the source.

Acceptance:

- Monitor Audio state model exists in source and docs.
- GUI can distinguish Monitor Audio disabled, preview-only, active, stale, and
  failed.
- Diagnostics can state where monitor levels came from.
- Production and monitor states are not conflated.

### Slice 5: Monitor Downmix, Telemetry, And CLI Proof

Goal: finish Monitor Audio data flow enough for automated proof.

Requirements:

- If monitor downmix code already exists, validate and connect it. If it does
  not exist, implement the smallest bounded downmix path that can be tested
  without hardware.
- Downmix must be deterministic and documented.
- Publish monitor route fields through versioned telemetry only if fields are
  not already present.
- Preserve schema compatibility rules:
  - increment schema version for incompatible shared-memory layout changes
  - use fixed-size fields
  - update `vlc2ss-telemetry-dump --json`
  - update Swift bridge tests
- Add CLI or smoke proof that monitor L/R activity is derived from known input,
  not copied blindly from production meters.
- Keep monitor proof separate from real CoreAudio physical output.

Acceptance:

- Monitor L/R telemetry advances during a suitable null/file smoke.
- A test proves monitor levels are separate from production meter display state.
- `vlc2ss-telemetry-dump --json` exposes enough monitor facts for the GUI to
  render honestly.
- No system audio route is opened.

### Slice 6: `vlc2ssgui` Monitor Audio Surface

Goal: finish the app-side Monitor Audio operator surface without redesigning the
approved shell.

Requirements:

- Main shows Monitor Output as a separate route from Production Render Output.
- Monitor VU uses Monitor Audio fields only.
- Settings shows monitor enable state, device/range fields if staged, and
  downmix policy in dense controls.
- Diagnostics shows monitor source, state, downmix policy, L/R activity,
  unavailable fields, and preview-only boundary.
- Keep trays title-only and collapsed by default in Settings and Diagnostics.
- Do not add top-right status bubbles, marketing copy, or explanatory filler in
  the main work surface.

Acceptance:

- No-provider state remains clean.
- Active telemetry state shows Monitor Output independently from production.
- Monitor Output is labeled preview-only unless production route proof exists.
- Diagnostics copy includes Monitor Audio state.
- GUI tests or focused model tests cover monitor state mapping.

### Slice 7: Headless Regression And Smoke Closure

Goal: make the monitor-audio and bug-fix work repeatable.

Requirements:

- Add or update a headless regression script for:
  - all-mono meter behavior
  - monitor L/R derivation
  - stale/no-provider behavior
  - diagnostics copy/model output where practical
- Include the regression in the smoke checklist only after it is reliable.
- Update README/runbook text to explain:
  - what monitor audio proves
  - what monitor audio does not prove
  - how to run the regression
  - known site/hardware gates
- Keep all proof language explicit: null/file/monitor-preview is not Sonic
  Sphere hardware proof.

Acceptance:

- Required validation commands pass.
- New regression command passes if added.
- `vlc2ss_buglist.md` is updated only for bugs actually fixed.
- Status docs say exactly which slice completed.
- Remaining work points cleanly to the CoreAudio production-output package.

## 6. Definition Of Done

This package is complete when:

1. Dirty worktree inventory is complete.
2. The context zip has an explicit include/exclude decision.
3. Accepted staging work is split into narrow commits or explicitly deferred.
4. Required validation commands pass before each commit.
5. Channel-map truth is source/test-backed, not inferred from compact labels.
6. Visible VU activity is telemetry-backed or explicitly labeled as fixture.
7. VU Settings tray follows the approved collapsed title-only tray rules.
8. Monitor VU reads Monitor Audio state, not production placeholders.
9. VU flicker is reduced without reintroducing idle CPU churn.
10. Diagnostics tab is responsive during active telemetry.
11. Monitor Audio has a documented source contract.
12. Monitor downmix or preview state is testable without hardware.
13. Telemetry and `vlc2ss-telemetry-dump --json` expose honest monitor facts.
14. `vlc2ssgui` displays Monitor Output separately from Production Render
    Output.
15. Diagnostics copy includes Monitor Audio state and proof boundaries.
16. README/runbook text explains what Monitor Audio proves and does not prove.
17. No real CoreAudio stream is opened without explicit approval.
18. No physical Sonic Sphere, Dante, or site-output proof is claimed.

## 7. Stop Conditions

Stop and report instead of guessing if:

- Dirty-tree ownership is ambiguous and staging would risk capturing unrelated
  work.
- Required validation fails for reasons that are not clearly in this package's
  scope.
- Monitor Audio requires opening a real CoreAudio stream to proceed.
- Any proposed fix would route live PCM through `vlc2ssgui`.
- Any proposed fix would put GUI/control/diagnostic work in `Play()`.
- Monitor VU cannot be separated from production meter state without a telemetry
  schema change.
- Diagnostics performance requires hiding required operational facts rather
  than fixing update cadence or threading.

## 8. Closeout Response Rule

Every implementation turn using this package must finish by stating:

- the slice number just completed
- the next slice number
- what the next slice is for
- in plain language, what the user is expected to check or test, if anything

If no user-side check is required, say that plainly.
