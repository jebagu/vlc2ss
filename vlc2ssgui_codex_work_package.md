# Codex Work Package: `vlc2ssgui` macOS Monitor App

Status: v0.1 locally validated; Slice 7 complete
Date: 2026-06-08  
Based on: `vlc2ss_monitor_app_prd.md`, `vlc2ss_vlc_system_prd.md`, `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md`  
Target: standalone `vlc2ssgui` monitor/control app for the VLC `vlc2ss` audio output module  
Scope: native macOS SwiftUI app, telemetry reader integration, three-tab operator UI, installed renderer inventory, diagnostics copy, and safe renderer-mode control surface  
Out of scope: web dashboard, VLC-embedded panel, Sonic Sphere hardware/Dante qualification, custom loudness/VU/PPM/true-peak standards, direct audio callback UI/control work

## 0. Validation Status

As of 2026-06-08, the full headless checklist passed from the repository root:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
```

Validated coverage:

- Swift unit tests: 23 tests, 0 failures.
- Deterministic `VLC2SSGUI.app` bundle creation.
- First file-backend smoke: stereo decoded input rendered to 31-channel `FL32`.
- `equal_mono_31` telemetry smoke: rendered-frame progress and output level activity observed.
- Renderer-control smoke: local Unix socket accepted `set_renderer_mode auto` and `restart_output_if_required`, then telemetry returned with auto-selected `stereo_2_0`.
- 5.1 smoke: valid `5_1` render path passed and forced `7_1` mismatch failed before rendered audio was written.
- Manual no-provider window capture: repo-built `.build/VLC2SSGUI.app` launched as a single process; Main showed `not live`, `not moving`, disabled renderer mode, empty meters, and no visible text overlap in the captured window.
- Idle CPU regression fixed during manual validation: meter Canvas drawing is no longer driven by an always-on 30 Hz animation timeline, and unchanged non-active telemetry snapshots no longer invalidate the SwiftUI tree every 100 ms. Fresh repo-built idle process measured about 0.5% CPU by `ps`, and `sample` showed the main thread blocked in `mach_msg` except for timer wakeups.

This is local development validation only. It does not prove real Sonic Sphere hardware, Dante, or site output.

## Terminology

- `VLC2SS` names this repo's VLC audio-output software.
- `vlc2ss` is the VLC module, CLI option, schema, path, and artifact prefix.
- `vlc2ssgui` names the standalone monitor/control app.
- `Sonic Sphere` means only the physical sphere, hardware, venue, or deployment target.
- `automatic renderer` means the plugin's existing `--vlc2ss-renderer=auto` behavior.
- `all-mono render path` means the existing built-in `equal_mono_31` renderer: average all decoded input channels per frame and copy that mono value to all 31 outputs.

## 1. Mission

Build a standalone native macOS app named `vlc2ssgui` that lets an operator see what the VLC `vlc2ss` audio output module is doing in real time.

The app must make the current signal path visible without requiring command-line log inspection:

- Is a VLC `vlc2ss` provider present?
- Is the provider publishing valid data, or only a discovery lease?
- What renderer is active?
- What backend is active?
- Are input and rendered output levels moving?
- Are timing, sequence, and error counters healthy?
- Which renderers are installed?
- Is the operator in automatic renderer mode or all-mono mode?

The app is not VLC. VLC remains the media player and transport frontend. The GUI only observes local telemetry and, once a safe control channel exists, requests limited non-realtime control actions.

## 2. Non-Negotiable Boundaries

1. Do not embed a custom panel inside VLC for this package.
2. Do not build this as a locally hosted web app for v1.
3. Do not use HTTP, UDP, WebSockets, Dante, or network transport for the primary local UI path.
4. Do not make the audio callback communicate directly with the GUI.
5. Do not add UI calls, JSON parsing, file scanning, network I/O, blocking locks, allocation, or control-channel waiting to `Play()`.
6. Do not mutate renderer topology, output channel count, or backend device identity in place from the GUI.
7. If a GUI action needs a VLC audio output restart, surface that fact and use the safe restart/control path only.
8. Treat provider discovery as separate from data truth. A registry file alone is not live playback proof.
9. Treat null/file backend tests as development proof only. Do not claim real Sonic Sphere hardware output from GUI smokes.
10. Do not invent LUFS, dBTP, VU, PPM, decay, hold, or custom loudness ballistics in this package.
11. Use raw `sample_peak_linear` and `rms_linear` as display activity values unless a later standards-backed meter package is approved.
12. Keep the UI dense and operational. Do not add marketing copy, oversized hero sections, decorative cards, or explanatory filler.

## 3. Required References Before Coding

Read these files first:

- `vlc2ss_monitor_app_prd.md`
- `vlc2ss_vlc_system_prd.md`
- `vlc2ss_realtime_31ch_telemetry_codex_work_package_v2.md`
- `modules/audio_output/vlc2ss/README.md`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_schema.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c`
- `bin/vlc2ss-telemetry-dump.c`
- `modules/audio_output/vlc2ss/vlc2ss_renderer_loader.h`
- `modules/audio_output/vlc2ss/renderers/README.md`
- `modules/audio_output/vlc2ss/renderers/sphere-fey-30.1.json`
- at least `modules/audio_output/vlc2ss/renderers/stereo_2_0/stereo_2_0.renderer.json`
- at least `modules/audio_output/vlc2ss/renderers/5_1/5_1.renderer.json`

Do not guess telemetry field names. Use the current schema and extend it deliberately when the UI requires fields that do not exist yet.

## 4. Current Checkout Facts

These facts are true in this checkout as of this work package:

- `vlc2ss_telemetry_snapshot_t` exists in `modules/audio_output/vlc2ss/vlc2ss_telemetry_schema.h`.
- `vlc2ss_telemetry_read_once()` exists in `modules/audio_output/vlc2ss/vlc2ss_telemetry_reader.c`.
- `vlc2ss-telemetry-dump` already reads active providers and can print text or JSON.
- Telemetry status values are `no_provider`, `stale`, `active`, and `invalid`.
- Current snapshot fields include provider ID, writer PID, schema version, renderer ID, backend name, sample rate, input/output channel counts, stream generation, rendered frame count, timing report count, underrun/overrun counters, file ring overrun count, level stats drop count, an error message, input level stats, and output level stats.
- Current telemetry does not yet publish every PRD field, including decoded layout name, renderer source, target topology, backend state enum, frame age as a ready-made field, pause/drain/flush counters, registry path, or shared-memory name.
- `equal_mono_31` is a built-in renderer path in the plugin and is the correct implementation target for the GUI's all-mono mode.
- Renderer JSON assets live under `modules/audio_output/vlc2ss/renderers/<renderer_id>/<renderer_id>.renderer.json`.

## 5. Product Shape

Build the first app as a native macOS SwiftUI app in this VLC checkout.

Preferred location:

```text
extras/vlc2ss/vlc2ssgui/
  Package.swift
  README.md
  Scripts/
    build-app-bundle.sh
    open-vlc2ssgui.sh
  Sources/
    VLC2SSGUIApp/
    VLC2SSGUICore/
    VLC2SSTelemetryBridge/
  Tests/
    VLC2SSGUICoreTests/
```

The app must be able to launch without VLC running. It should show a useful no-provider state instead of crashing or requiring a fixture.

The app must build without third-party Swift package dependencies unless a later work package explicitly approves one. Use SwiftUI, Foundation, Combine/Observation, and system APIs.

## 6. App Architecture

Use three layers:

1. `VLC2SSTelemetryBridge`
   - Bridges the existing C telemetry reader into Swift.
   - Preserves the current C schema as the ABI source of truth.
   - Exposes a small Swift-safe result type.

2. `VLC2SSGUICore`
   - Polls telemetry off the main thread.
   - Normalizes provider states, stale data, and display models.
   - Enumerates installed renderers from the renderer asset tree.
   - Builds diagnostics text for copy/export.
   - Owns command state for renderer mode.

3. `VLC2SSGUIApp`
   - SwiftUI app shell.
   - Top tab bar with Main, Settings, and Diagnostics.
   - Dense operational views.
   - No direct `shm_open`, registry scanning, or file parsing on the main thread.

### 6.1 Telemetry Bridge

Preferred bridge behavior:

- Compile or link the existing `vlc2ss_telemetry_reader.c` and headers into the GUI package.
- Do not manually duplicate C struct layout in Swift unless unavoidable.
- If Swift mirrors any C structs, add tests that assert sizes, array counts, and field conversion against the C bridge.
- The app should call a bridge wrapper around `vlc2ss_telemetry_read_once(provider, stale_after_ms, &result)`.
- The bridge should expose strings as copied Swift `String` values, not borrowed C pointers.
- Poll cadence should default to 10 Hz for early builds, then move to 30 Hz only after UI performance is smooth.

Bridge output model should include:

```text
status
sequence
providerID
writerPID
schemaVersion
rendererID
backendName
sampleRate
inputChannelCount
outputChannelCount
streamGeneration
renderedFrames
timingReportCount
underrunCount
overrunCount
fileRingOverrunCount
levelStatsDropCount
errorMessage
inputLevels[0..<min(inputChannelCount, 32)]
outputLevels[0..<min(outputChannelCount, 31)]
lastReadWallClock
```

For fields not yet present in telemetry, the app must use an explicit unavailable state rather than guessing.

### 6.2 Renderer Inventory

The Settings tab must list installed renderers.

Inventory source:

```text
modules/audio_output/vlc2ss/renderers
```

Rules:

1. Discover directories containing `<renderer_id>.renderer.json`.
2. Parse JSON with `Foundation.JSONSerialization` or `Codable`.
3. Extract at least:
   - renderer ID
   - display name when present
   - family when present
   - channel count
   - output count
   - LFE output index
   - target topology reference when available
   - file path
   - validation state
4. Include `equal_mono_31` as a separate built-in renderer entry, not as a packaged renderer JSON.
5. Do not scan inside the audio callback. Renderer inventory is app-only and can refresh manually or at app launch.
6. If the renderer root is missing, show Settings with an empty/error state and keep Main usable.

Renderer list sort order:

1. built-in `equal_mono_31`
2. common bed layouts in natural order: mono, stereo, quad, 5.1, 7.1, height layouts
3. remaining renderers alphabetically

### 6.3 Renderer Mode Control

The Main tab must show a segmented choice:

```text
Automatic | All Mono
```

Semantics:

- `Automatic` maps to plugin renderer setting `auto`.
- `All Mono` maps to plugin renderer setting `equal_mono_31`.
- In read-only builds, or when no safe control channel is available, the control is visible but disabled.
- When disabled, it must still show the current mode inferred from telemetry:
  - `renderer_id == "equal_mono_31"` means All Mono
  - anything else means Automatic or active renderer, depending on current schema
- When enabled, changing the selection must use a non-realtime local control channel.
- If changing renderer mode requires an audio-output restart, the GUI must make the requested/pending state visible and must not pretend the mode changed until telemetry confirms the new renderer.

Plugin/control-channel requirements for enabling this control:

- Add a local-only Unix domain socket or equivalent local control channel outside the audio callback.
- Accept a minimal command model:

```text
set_renderer_mode auto
set_renderer_mode equal_mono_31
get_renderer_mode
restart_output_if_required
```

- Validate commands on a non-audio thread.
- Do not update renderer topology or allocated buffer sizes in-place from the audio callback.
- Report command result and whether restart is required.
- Publish the active renderer ID through telemetry after the change.

If control-channel work is deferred, the GUI work package is still acceptable with the segmented control disabled, provided the disabled state is explicit and the tests cover it.

## 7. User Interface Requirements

The app must use a top tab structure:

```text
Main | Settings | Diagnostics
```

Use `TabView` or an equivalent native SwiftUI tab/segmented top navigation. Main must be the default selected tab.

### 7.1 Main Tab

Main contains the real-time operating surface.

Required areas:

1. Status strip
   - provider state
   - VLC connection
   - renderer
   - backend
   - sample rate
   - input channel count/layout if available
   - output channel count
   - frame age

2. Renderer mode
   - `Automatic | All Mono` segmented control
   - disabled until a safe control channel exists
   - pending/confirmed state visible if enabled later

3. Transport and health state
   - playing/active inferred from rendered frame and sequence movement
   - paused/draining/flushed if schema later exposes it
   - warning/error count
   - underrun/overrun/drop counters

4. Main meter area
   - input meter bank up to 32 channels
   - rendered output meter map with 31 channels
   - separate sub/LFE meter for output index 30
   - stale meter indication when sequence or heartbeat stops advancing

5. Right inspector
   - current renderer details
   - target/topology details when available
   - timing details
   - latest error

The meter view must not resize unpredictably as values update. Use stable grid tracks and fixed meter dimensions.

### 7.2 Settings Tab

Settings contains lower-frequency inspection/configuration.

Required sections:

1. Theme/Skin placeholder
   - A compact placeholder section for color themes or skins.
   - No persistence required in the first build.
   - Do not spend implementation time on a theme system beyond this placeholder unless the user explicitly expands scope.

2. Installed renderers
   - List all packaged renderer JSON entries.
   - Include built-in `equal_mono_31`.
   - Show renderer ID, channel count, output count, LFE output index, family/display name when present, and validation state.
   - Provide refresh.
   - Provide path copy for a selected renderer.

### 7.3 Diagnostics Tab

Diagnostics contains all operational details not assigned to Main or Settings.

Required fields:

- provider selector
- provider status
- VLC writer PID
- schema version
- provider ID
- shared-memory name when available
- registry path
- last app read time
- heartbeat age
- sequence
- stream generation
- rendered frame count
- timing report count
- underrun count
- overrun count
- file ring overrun count
- level stats drop count
- error message
- full warning/error list
- copy diagnostics button

The copy diagnostics button must place a plain-text diagnostic bundle on the pasteboard. It must include the current telemetry snapshot, renderer inventory summary, app version/build if available, and unavailable-field notes.

## 8. Telemetry Schema Expansion

The GUI can ship against current schema fields, but the PRD target needs a richer snapshot.

Add schema fields only in a deliberate telemetry slice. Do not opportunistically change the ABI while building UI widgets.

Recommended schema v2 additions:

```text
input_layout_name
renderer_source
target_topology_id
backend_state
pause_count
flush_count
drain_count
render_error_count
backend_error_count
publisher_drop_count
shared_memory_name or provider shm name in registry-visible diagnostics
```

Schema expansion rules:

1. Increment `VLC2SS_TELEMETRY_SCHEMA_VERSION`.
2. Preserve the existing v1 reader path or clearly update all tests/smokes.
3. Keep fixed-size strings and arrays.
4. Do not put pointers, heap objects, or variable-length payloads in shared memory.
5. Update `vlc2ss-telemetry-dump --json`.
6. Update GUI bridge tests.
7. Update runtime smoke assertions only after the publisher actually provides the fields.

Until schema v2 exists, the GUI should show unavailable values cleanly.

## 9. Proposed File Layout

```text
extras/vlc2ss/vlc2ssgui/
  Package.swift
  README.md
  Scripts/
    build-app-bundle.sh
    open-vlc2ssgui.sh
  Sources/
    VLC2SSTelemetryBridge/
      include/
        VLC2SSTelemetryBridge.h
      VLC2SSTelemetryBridge.c
    VLC2SSGUICore/
      TelemetrySnapshot.swift
      TelemetryReader.swift
      TelemetryPoller.swift
      ProviderState.swift
      LevelModel.swift
      RendererInventory.swift
      RendererMode.swift
      DiagnosticsBundle.swift
      AppPaths.swift
    VLC2SSGUIApp/
      VLC2SSGUIApp.swift
      RootView.swift
      MainTabView.swift
      SettingsTabView.swift
      DiagnosticsTabView.swift
      StatusStripView.swift
      RendererModeControl.swift
      MeterBankView.swift
      SpeakerOutputMapView.swift
      RightInspectorView.swift
      RendererListView.swift
      DiagnosticsCopyView.swift
  Tests/
    VLC2SSGUICoreTests/
      TelemetrySnapshotTests.swift
      RendererInventoryTests.swift
      DiagnosticsBundleTests.swift
      RendererModeTests.swift
```

If SwiftPM cannot cleanly build a SwiftUI app bundle in this checkout, keep the Swift package for code/tests and add a small app-bundle build script. Do not replace the app with a web dashboard.

## 10. Build And Launch Requirements

Add scripts:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/build-app-bundle.sh
extras/vlc2ss/vlc2ssgui/Scripts/open-vlc2ssgui.sh
```

Expected behavior:

- `swift build` from `extras/vlc2ss/vlc2ssgui` builds the code.
- The build script creates or refreshes a local `VLC2SSGUI.app` bundle in a deterministic path under the package build/output directory.
- The open script launches the repo-built app, not a stale installed copy.
- The README documents the exact launch path.

Do not require Xcode project generation for the first slice unless SwiftPM cannot build the app.

## 11. Implementation Slices

### Slice 1: Scaffold And No-Provider UI

Deliverables:

- SwiftPM package under `extras/vlc2ss/vlc2ssgui`.
- SwiftUI app shell.
- Top tabs: Main, Settings, Diagnostics.
- App launches without VLC running.
- Main shows no provider found.
- Diagnostics shows no provider found and registry path if available.
- Settings shows theme/skin placeholder and empty renderer list if renderer root is not found.

Acceptance:

- `swift build` succeeds.
- App launches from repo script.
- No-provider screenshot or visual check confirms all three tabs are reachable.

### Slice 2: C Telemetry Bridge

Deliverables:

- C bridge wrapping the existing telemetry reader.
- Swift model conversion for current schema fields.
- Background polling with configurable interval.
- Main and Diagnostics update from live or stale telemetry.

Acceptance:

- Unit tests cover status conversion and empty/stale/active snapshots.
- App does not call C telemetry reader on the main thread.
- App distinguishes no provider, stale, invalid, and active.
- `vlc2ss-telemetry-dump --json` and GUI show the same core values for a live smoke.

### Slice 3: Main Dashboard

Deliverables:

- Status strip.
- Renderer mode segmented control, disabled unless control channel exists.
- Transport/health state.
- Input meter bank.
- 31-channel output meter map.
- Separate sub/LFE meter for output index 30.
- Right inspector.

Acceptance:

- Running an `equal_mono_31` smoke shows renderer `equal_mono_31`, 31 output channels, and moving output levels.
- Stopping VLC makes meter state stale instead of freezing as live.
- Layout remains stable while level values change.

### Slice 4: Settings Renderer Inventory

Deliverables:

- Renderer root discovery.
- Installed renderer list.
- Built-in `equal_mono_31` entry.
- Renderer validation state.
- Refresh button.
- Copy selected renderer path.
- Theme/skin placeholder.

Acceptance:

- Renderer count matches the JSON renderer directories under `modules/audio_output/vlc2ss/renderers`.
- Stereo and 5.1 renderers show correct IDs and channel counts.
- Missing renderer root produces a clean Settings error state.

### Slice 5: Diagnostics And Copy Bundle

Deliverables:

- Provider selector.
- Full current telemetry values.
- Sequence, heartbeat, frame age, stream generation, rendered frames, and counters.
- Registry path and shared-memory name where available.
- Copy diagnostics.

Acceptance:

- Copy diagnostics puts deterministic plain text on the pasteboard.
- Diagnostics identify unavailable fields rather than omitting them silently.
- Diagnostics output is useful for bug reports without opening logs.

### Slice 6: Minimal Renderer Mode Control Channel

Only start this slice after the read-only monitor is proven.

Deliverables:

- Local-only control channel outside the audio callback.
- Minimal renderer-mode command model.
- GUI control enablement when control channel is connected.
- Pending/restart-required state.
- Telemetry confirmation of active mode after restart.

Acceptance:

- Switching to All Mono requests `equal_mono_31`.
- Switching to Automatic requests `auto`.
- If restart is required, GUI shows pending state until telemetry confirms the renderer.
- No control-channel code is reachable from `Play()`.
- Failed commands surface as visible operator errors.

### Slice 7: Packaging, Runbook, And Smoke Checklist

Deliverables:

- `extras/vlc2ss/vlc2ssgui/README.md`.
- Build/open scripts.
- Smoke checklist for no provider, equal_mono_31, auto stereo, stale provider, and diagnostics copy.
- Optional generated app icon can wait; do not block functional acceptance on branding.

Acceptance:

- A fresh developer can build and launch the app from the README.
- Smokes run without Sonic Sphere hardware.
- Runtime proof clearly says null/file backend is not hardware-output proof.

## 12. Required Smoke Commands

Use existing VLC2SS smoke patterns where possible.

Expected equal-mono smoke:

```sh
bash modules/audio_output/vlc2ss/tools/run_equal_mono_31_smoke.sh
```

Expected first smoke:

```sh
bash modules/audio_output/vlc2ss/tools/run_first_smoke.sh
```

Manual telemetry comparison:

```sh
build/bin/vlc2ss-telemetry-dump --json --once
```

The GUI must agree with `vlc2ss-telemetry-dump` on:

- status
- provider ID
- renderer ID
- backend name
- sample rate
- input channel count
- output channel count
- rendered frame count trend
- level activity trend

## 13. Visual Direction

The app should look like a compact audio operations surface:

```text
+--------------------------------------------------------------------------+
| Main | Settings | Diagnostics                                            |
+--------------------------------------------------------------------------+
| LIVE | Renderer: equal_mono_31 | Backend: file | 48 kHz | In 2 | Out 31 |
| Renderer Mode: [ Automatic | All Mono ]                                  |
+-----------------------------+----------------------+---------------------+
| Input Meters                | Output Map           | Inspector           |
| L   #######                 | 01 ####  02 ####     | Renderer details    |
| R   #######                 | ...                  | Topology details    |
|                             | 30 ####  Sub ####    | Timing details      |
| Transport: active           |                      | Latest error        |
+-----------------------------+----------------------+---------------------+
```

Use restrained color:

- green/blue for live healthy state
- yellow for stale/pending
- red for invalid/error
- neutral gray for unavailable

Avoid a one-color theme. Avoid decorative cards inside cards. Keep text compact and stable.

## 14. Tests

Add focused tests for:

- telemetry status mapping
- stale age calculation
- renderer mode inference from renderer ID
- diagnostics text generation
- renderer inventory parsing
- missing renderer root behavior
- built-in `equal_mono_31` inventory entry
- meter normalization from `sample_peak_linear` and `rms_linear`

If UI tests are practical:

- launch no-provider app
- switch among Main, Settings, Diagnostics
- verify Settings includes renderer list
- verify Diagnostics copy button exists

Do not make visual tests depend on real Sonic Sphere hardware.

## 15. Definition Of Done

This work package is complete when:

1. `vlc2ssgui` builds from the repo.
2. The repo-built app launches through a deterministic script.
3. The app has Main, Settings, and Diagnostics tabs.
4. Main shows status strip, renderer mode, transport/health state, meters, output map, sub/LFE meter, and inspector.
5. Settings shows theme/skin placeholder and installed renderer list, including built-in `equal_mono_31`.
6. Diagnostics shows provider/schema/sequence/counter details and can copy a diagnostic bundle.
7. The app handles no provider, stale provider, invalid provider, and active provider states.
8. The app reads current telemetry through the existing C reader contract or a deliberate schema-compatible bridge.
9. `vlc2ss-telemetry-dump` and GUI agree on live core values during at least one smoke.
10. The renderer mode control is visible on Main.
11. If no control channel exists, the renderer mode control is disabled and honest.
12. If the control channel is implemented, switching Auto/All Mono uses non-realtime control and waits for telemetry confirmation.
13. No GUI/control code is reachable from the VLC audio callback.
14. README/runbook documents build, launch, smoke, limitations, and hardware-proof boundary.

## 16. Known Risks

- SwiftPM app bundle creation may need a small custom script for a proper macOS `.app`.
- The current telemetry schema is enough for a useful first GUI but not enough for every PRD field.
- Enabling the Auto/All Mono control requires plugin-side control-channel work.
- Renderer inventory parsing should not reuse the plugin's private C JSON parser unless that parser is intentionally exposed; app-side Foundation parsing is simpler.
- Native app visual verification may require manual screenshot or local app launch proof on macOS.

## 17. Stop Conditions

Stop and report instead of guessing if:

- SwiftPM cannot build any SwiftUI app target in this checkout.
- Telemetry bridge cannot safely compile or link the current C reader.
- The GUI would require changing `Play()` to communicate with UI/control code.
- A renderer-mode change would require unsafe in-place mutation of allocated renderer/backend state.
- Smoke tests cannot produce a live provider after the telemetry CLI still works.

Do not paper over these with a fake UI state. The monitor's purpose is operational truth.
