# Work Package: Update VLC2SS PRDs for Expert Deployment, Approved GUI Direction, CoreAudio Device Selection, and Dual Output Model

Date: 2026-06-09
Owner: Codex
Scope: documentation only
Primary files:

- `vlc2ss_vlc_system_prd.md`
- `vlc2ss_monitor_app_prd.md`

Secondary files to check for consistency only:

- `vlc2ssgui_codex_work_package.md`
- `vlc2ss_vlc_aout_codex_work_package.md`
- `modules/audio_output/vlc2ss/README.md`
- `modules/audio_output/vlc2ss/SPATGRIS_MBAP_KERNEL.md`

Do not modify code in this package unless a markdown lint/test command requires generated documentation indexes.

## 1. Product decision summary

Update the PRDs to reflect these decisions:

1. Distribution is expert-only, one-off, site-specific deployment.
2. There will be no signed package, notarized installer, self-service installer, App Store distribution, or generic public install path in v1.
3. The existing `vlc2ssgui` UI direction is approved. Preserve the current Main / Settings / Diagnostics structure. Extend it, do not redesign it.
4. macOS is the deployment target. The real backend should be CoreAudio device output.
5. Dante Virtual Soundcard, Loopback, BlackHole, aggregate devices, and physical multichannel interfaces are selectable CoreAudio output devices. They are not separate backend families in the PRD.
6. Add a dual-output product model:
   - Production Render Output: rendered 30.1, 31 logical channels.
   - Monitor Output: separately routable stereo downmix of the current VLC decoded stream.
7. The companion app controls and displays both output routes. The VLC plugin owns realtime audio rendering, output, and telemetry. The helper app must not become the realtime audio engine.
8. Monitor Output is for confidence monitoring and preview. It is not proof that the Production Render Output is working.

## 2. Non-negotiable language changes

### 2.1 Expert-only deployment

In `vlc2ss_vlc_system_prd.md`, replace any product implication that the install path is public, packaged, signed, notarized, or self-service.

Current release-baseline text says distribution and install target stable VLC 3.0.23 and a matching VLC build/app carrying `libvlc2ss_plugin` with regenerated plugin cache. Keep the stable VLC 3.0.23 compatibility point, but reframe it as expert deployment, not productized packaging.

Add or replace with:

```md
Release and deployment baseline:

- VLC2SS v1 is an expert-only, one-off, site-specific deployment.
- There is no signed package, notarized installer, App Store build, or public self-service installation path in scope for v1.
- The expected installer is a developer, audio engineer, or site technician who can build, place, configure, and validate the VLC2SS module and companion app manually.
- The deployment target remains a stable desktop VLC baseline, currently VLC 3.0.23. `/Applications/VLC.app` was verified on 2026-06-10 as VLC 3.0.23.
- The deliverable is a matching VLC build/app that carries `libvlc2ss_plugin` in the normal VLC plugin directory with a regenerated plugin cache.
- VLC 4.x builds, including `build-v2`, are deprecated for install, packaging, and distribution.
- Do not copy a 4.x-built plugin into a 3.0.x app.
- Install success is not defined by files existing on disk. Install success requires local smoke validation and site-specific route validation.
```

Add an expert deployment flow:

```md
Expert deployment flow:

1. Build or obtain the VLC 3.0.23-compatible VLC2SS branch.
2. Confirm the `vlc2ss` audio output module builds and registers.
3. Place the module into the selected matching VLC build/app.
4. Regenerate the VLC plugin cache when required.
5. Place renderer/kernel assets in the configured renderer root.
6. Launch VLC with `--aout=vlc2ss` using the null backend.
7. Validate renderer selection and telemetry.
8. Validate file-backend output.
9. Configure the CoreAudio production output device.
10. Configure the optional monitor output device.
11. Run the production route/channel test at low level.
12. Save deployment notes for that machine and route.
```

### 2.2 Approved GUI direction

In `vlc2ss_monitor_app_prd.md`, add a section near the Summary or Product Shape:

```md
## Approved UI Direction

The existing `vlc2ssgui` Main / Settings / Diagnostics layout is the approved product direction.
Future work must extend this layout, not replace it.

The app should remain dense, operational, and low-noise. Do not turn it into a marketing surface, landing page, or wizard-only app.

Approved structure:

- Main: live signal path, status, input meters, production output meters, sub/LFE meter, monitor output meters, urgent warnings.
- Settings: renderer selection, production output device selection, monitor output device selection, active profile, route-test controls.
- Diagnostics: provider state, telemetry state, backend facts, device facts, error counters, logs, copy diagnostics.
```

Preserve all current validation facts about the local `extras/vlc2ss/vlc2ssgui` implementation. Do not imply those controls are already fully implemented unless the code proves it.

### 2.3 Rename the operator concept, not the internal target

Keep the internal name `vlc2ssgui` where the repo and code use it.

For user-facing prose, introduce:

```md
VLC2SS Control is the operator-facing name for the standalone `vlc2ssgui` app.
```

Do not require a code rename in this package.

## 3. CoreAudio backend and device selection

In `vlc2ss_vlc_system_prd.md`, update backend language.

Current backend language allows future CoreAudio, JACK, ASIO, Dante-facing, or transport-specific backends. Tighten the macOS deployment target:

```md
### CoreAudio Production Backend

For macOS v1 site deployment, the real output backend is CoreAudio multichannel device output.

Selectable production devices may include:

- Dante Virtual Soundcard
- Loopback
- BlackHole 64ch or larger
- Aggregate Device
- Physical multichannel CoreAudio interface

These are CoreAudio devices, not separate VLC2SS backend families.

The production route must fail before playback starts when:

- the selected device cannot expose at least 31 output channels;
- the selected channel range is invalid;
- the requested sample rate cannot be opened or proven;
- the actual device format suggests downmix, truncation, channel duplication, or unstable channel count;
- the configured production route is missing or disconnected.

For the standard Sonic Sphere target:

- outputs 0..29 are dome speakers 1..30;
- output 30 is sub/LFE;
- optional physical channels above 31 must be silent unless explicitly assigned by the route contract.
```

Keep `null` and `file` as development/test backends.

Update any `default` backend language so it does not hide the real macOS route. Acceptable wording:

```md
`default` may resolve to the configured production CoreAudio route in a site profile. It must still fail clearly when that route cannot be opened or validated. The plugin must never silently substitute `null` for a failed production route.
```

## 4. Dual output model

Add a new section to both PRDs, with the system PRD owning architecture and the monitor app PRD owning UI behavior.

### 4.1 System PRD insertion

Add under System Overview or Component Requirements:

```md
## Dual Output Model

VLC2SS supports two independent output routes.

### Production Render Output

The Production Render Output is the authoritative Sonic Sphere path.
It receives the selected renderer/kernel output and writes 31 logical channels to the selected CoreAudio production device.

For the standard 30.1 target:

- logical channels 0..29 are Sonic Sphere dome speakers 1..30;
- logical channel 30 is sub/LFE.

Production success requires the production route to write the expected channel count to the selected production device and pass the site route test.

### Monitor Output

The Monitor Output is a separately routable stereo downmix of the current decoded VLC stream.
It is intended for headphones, booth monitors, local speakers, Loopback, BlackHole, or other confidence-monitoring routes.

The monitor output is not production proof.
Monitor-only playback must be labeled Preview Only.

### Ownership

The `vlc2ss` plugin owns audio production for both routes.
The companion app selects, displays, and controls the routes through the non-realtime control channel.
The companion app must not be required for the audio callback to complete.
```

### 4.2 Monitor app PRD insertion

Add under Current Signal Path or Suggested UI Layout:

```md
## Dual Route UI Model

The app must show two explicit route strips.

Production:

- Input layout and sample rate.
- Renderer or kernel ID.
- Production output device.
- Production channel range.
- State: inactive, starting, active, failed, preview-only, or muted.

Monitor:

- Source: decoded VLC stream monitor downmix.
- Monitor output device.
- Monitor format, normally stereo.
- State: disabled, active, failed, muted, or preview-only.

The UI must not label Monitor Output as Sonic Sphere output.
The UI must not treat monitor meters as proof of production output.
```

## 5. Monitor/downmix policy

Add this to the system PRD:

```md
### Monitor Downmix Policy

The monitor route should use a deterministic VLC2SS monitor downmix of the current decoded VLC PCM.
It must use the same resolved VLC input layout and stream order as the production renderer.

The implementation may reuse conventional VLC role semantics and ordinary surround downmix coefficients, but VLC2SS must log and expose the selected monitor downmix policy.

Monitor downmix output:

- is stereo by default;
- is independently mutable, gainable, and routable;
- must never mutate production audio;
- must never redefine the production topology;
- must never be treated as proof of production route success.
```

Add this to the monitor PRD:

```md
Monitor controls:

- Enable/disable monitor output.
- Select monitor output device.
- Show monitor L/R meters.
- Mute monitor output.
- Show monitor downmix policy.
- Show Preview Only when production is not active.
```

## 6. Settings ownership and single source of truth

Add to the system PRD:

```md
## Active Profile

VLC2SS uses one active site profile as the source of truth for operator-selectable route settings.

The companion app edits the active profile.
The plugin reads the active profile at startup and when a VLC-safe restart/apply path is used.
VLC itself should only show minimal status and the active profile name.

Suggested profile fields:

- renderer_id or kernel_id
- renderer_path or kernel_package_path
- renderer_mode
- production_coreaudio_device_uid
- production_coreaudio_device_name_snapshot
- production_output_channel_start
- production_output_channel_count
- monitor_enabled
- monitor_coreaudio_device_uid
- monitor_coreaudio_device_name_snapshot
- monitor_output_channel_start
- monitor_output_channel_count
- monitor_downmix_policy
- sample_rate_policy
- buffer_policy
- fallback_policy
- telemetry_enabled
```

Add to the monitor PRD:

```md
Settings tab ownership:

- Renderer selection lives in VLC2SS Control.
- Production output device selection lives in VLC2SS Control.
- Monitor output device selection lives in VLC2SS Control.
- Route tests live in VLC2SS Control.
- VLC preferences should not duplicate these settings beyond showing the active profile and opening VLC2SS Control.
```

## 7. Failure rules

Add to both PRDs, with wording adjusted to the document scope:

```md
Failure rules:

- If Production Output fails, production playback must fail clearly before start or stop with a visible error. Do not silently continue as if 30.1 output is active.
- If Monitor Output fails, keep Production Output running when production is healthy and show Monitor Output failed.
- If both routes target the same CoreAudio device, require non-overlapping channel ranges or an explicit route contract.
- If Production Output is muted or unavailable while Monitor Output is active, label the state Preview Only.
- If the production device exposes fewer than 31 channels, fail production route validation.
- If CoreAudio reports an actual format inconsistent with the requested production channel count, mark downmix/truncation risk and fail strict production.
- Never silently switch renderer, production device, or monitor device during active playback.
- When a change requires a VLC-safe output restart, show Restart Required rather than pretending the setting applied live.
```

## 8. Route test requirement

Add to the system PRD and monitor PRD:

```md
## Route Test

VLC2SS Control must support a route/channel test for the production output.

Minimum route-test functions:

- test production output 1;
- test production output 2;
- continue through production output 30;
- test production output 31 as sub/LFE;
- all spatial outputs, low level;
- sub/LFE only;
- monitor L/R test.

The UI must show the corresponding meters during each test.
A route test passing in the monitor path does not prove production output.
A route test passing through null or file backend does not prove physical output.
```

## 9. UI edits by tab

Update `vlc2ss_monitor_app_prd.md` Suggested UI Layout.

### Main tab

Add two route strips above the existing meter area:

```md
Production
Input: 5.1, 48 kHz
Renderer: Sonic Sphere 30.1
Output: Dante Virtual Soundcard, channels 1-31
State: Active

Monitor
Downmix: Stereo monitor
Output: MacBook Speakers
State: Active
```

Keep the existing meter layout and add monitor meters:

```md
Main area:

- input meter bank;
- production 30-speaker output meter map;
- sub/LFE meter;
- monitor L/R meter;
- warning/error strip.
```

### Settings tab

Add:

```md
Settings tab sections:

- Active profile.
- Renderer selection.
- Production Output Device.
- Production channel range.
- Monitor Output Device.
- Monitor enable/mute/gain.
- Route Test.
- Apply / Restart Required state.
```

### Diagnostics tab

Add facts:

```md
Dual-output diagnostics:

- production_device_uid
- production_device_name
- production_requested_channels
- production_actual_channels
- production_channel_range
- production_sample_rate
- production_backend_state
- production_downmix_or_truncation_risk
- monitor_device_uid
- monitor_device_name
- monitor_format
- monitor_downmix_policy
- monitor_backend_state
- monitor_enabled
- preview_only_state
```

## 10. Telemetry/schema implications

Do not implement schema changes in this package, but update PRDs to require versioned telemetry extensions for dual output.

Add:

```md
Dual-output telemetry must remain versioned and backwards-compatible.
Telemetry should distinguish:

- source input meters;
- production renderer meters;
- production physical output write meters when available;
- monitor output meters;
- sub/LFE meter;
- production route state;
- monitor route state;
- production device facts;
- monitor device facts;
- preview-only state.

Meters must not consume, mutate, or gate audio.
Physical output meters may only be labeled physical when they are attached to the actual output write path or verified capture path.
```

## 11. Milestone updates

Update milestones in `vlc2ss_vlc_system_prd.md` so site deployment is clearly separate from local validation.

Suggested milestone edits:

```md
### Milestone 5: CoreAudio Backend And Expert Deployment

- CoreAudio production output backend.
- Production device selection by UID/name.
- Required channel-count validation.
- Requested-vs-actual device format diagnostics.
- Production route failure on invalid devices.
- Expert deployment instructions for VLC 3.0.23-compatible builds.

### Milestone 6: Dual Output And Site Qualification

- Production Render Output route.
- Monitor Output route.
- Independent CoreAudio device selection for both routes.
- Monitor downmix policy.
- Route/channel test UI.
- Site-specific Sonic Sphere/Dante acceptance.
```

If you keep five milestones, merge these into the existing Milestone 5 but make the dual-output and expert-deployment requirements explicit.

## 12. Acceptance criteria updates

Add to `vlc2ss_vlc_system_prd.md` acceptance criteria:

```md
Additional acceptance criteria before site deployment:

- PRD explicitly states expert-only one-off deployment and no signed package requirement.
- VLC2SS builds against the intended VLC 3.0.23-compatible target or the documented stable replacement.
- The selected production CoreAudio device exposes at least 31 output channels.
- Production route fails clearly when channel count, sample rate, or device identity cannot be proven.
- Production Output and Monitor Output are displayed as separate routes.
- Monitor Output can be routed independently from Production Output.
- Monitor-only playback is labeled Preview Only.
- Renderer selection is controlled by VLC2SS Control or an active profile, not duplicated in multiple places.
- Production output device selection is controlled by VLC2SS Control or an active profile.
- Monitor output device selection is controlled by VLC2SS Control or an active profile.
- Route test can walk production outputs 1 through 31 and monitor L/R.
- Null/file backend tests remain explicitly non-hardware proof.
```

Add to `vlc2ss_monitor_app_prd.md` acceptance criteria:

```md
Additional UI acceptance criteria:

- Existing Main / Settings / Diagnostics layout remains recognizable.
- Main tab shows Production and Monitor route strips.
- Main tab shows input meters, production meters, sub/LFE meter, and monitor L/R meters.
- Settings tab exposes renderer selection, production output device selection, monitor output device selection, and route-test controls.
- Diagnostics tab exposes dual-output device and route facts.
- Errors are visible without opening logs.
- Preview Only state is visually distinct from Production Active.
```

## 13. Non-goals to add

Add these to the appropriate Non-Goals sections:

```md
- Do not create a signed/notarized installer or public package for v1.
- Do not require self-service installation.
- Do not redesign the existing `vlc2ssgui` layout from scratch.
- Do not move 31-channel meters or route-test UI into VLC itself.
- Do not make BlackHole, Loopback, or Dante Virtual Soundcard separate backend abstractions. They are selectable CoreAudio devices.
- Do not treat Monitor Output as proof of Production Output.
- Do not route live PCM through the helper app as a requirement for audio playback.
- Do not silently fall back from Production Output to Monitor Output.
```

## 14. Suggested final document shape

After edits, the top-level PRD should read as:

```text
Release and deployment baseline
Terminology
1. Summary
2. Problem
3. Product Goals
4. Non-Goals
5. Users
6. System Overview
7. Component Requirements
   7.1 VLC audio output plugin
   7.2 Renderer runtime
   7.3 Static kernel packages
   7.4 Kernel creation workflow
   7.5 Backends and CoreAudio device output
   7.6 Dual output model
   7.7 Telemetry publisher
   7.8 vlc2ssgui / VLC2SS Control
8. Key User Flows
9. Acceptance Criteria
10. Milestones
11. Risks and Open Questions
12. Documentation Requirements
13. Current Checkout Snapshot
```

The monitor PRD should read as:

```text
Terminology
1. Summary
1.1 Current Validation
1.2 Approved UI Direction
2. Problem
3. Goals
4. Non-Goals
5. Users
6. Product Shape
7. Architecture
8. Monitor and Control Requirements
9. Suggested UI Layout
10. Telemetry Data Model
11. Control Model
12. Acceptance Criteria
```

Exact numbering can differ if the current document structure makes a smaller edit cleaner. Keep section references coherent.

## 15. Validation commands

Run whatever markdown checks exist in the repo. If none are defined, at minimum run:

```sh
rg -n "signed|notarized|installer|package|public install|self-service" vlc2ss_vlc_system_prd.md vlc2ss_monitor_app_prd.md
rg -n "Main / Settings / Diagnostics|Production Output|Monitor Output|CoreAudio|Dante Virtual Soundcard|BlackHole|Loopback|Preview Only" vlc2ss_vlc_system_prd.md vlc2ss_monitor_app_prd.md
rg -n "audio callback|non-realtime|Unix domain socket|shared-memory" vlc2ss_vlc_system_prd.md vlc2ss_monitor_app_prd.md
```

Review results manually. Mentions of `package` are acceptable for `.sskernel` packages. Mentions of signed installers or public package distribution should be absent or explicitly marked out of scope.

## 16. Definition of done

This work is done when:

1. `vlc2ss_vlc_system_prd.md` explicitly states expert-only, one-off deployment and no signed/public installer path.
2. `vlc2ss_monitor_app_prd.md` explicitly states the existing `vlc2ssgui` layout is approved and should be extended, not replaced.
3. Both PRDs define Production Render Output and Monitor Output.
4. Both PRDs make Monitor Output independently routable and not production proof.
5. CoreAudio is named as the macOS real backend, with Dante Virtual Soundcard, Loopback, BlackHole, aggregate devices, and physical interfaces treated as selectable CoreAudio devices.
6. Renderer selection, production device selection, monitor device selection, meters, and route tests are assigned to VLC2SS Control, not VLC's native UI.
7. Realtime safety rules remain intact: no UI, blocking control, file parsing, route scanning, or allocation in the audio callback.
8. Existing local validation facts are preserved and not overstated into site/hardware proof.
9. Acceptance criteria include expert deployment, dual-route UI, CoreAudio device proof, route testing, and Preview Only labeling.
10. Related documentation references remain aligned.

## 17. Tone and style

Use concise product language.
Do not add marketing copy.
Do not imply a general consumer product.
Do not over-explain VLC.
Do not use “magic,” “seamless,” or “just works” language where proof is required.
Prefer operator-truth wording: selected, requested, actual, valid, failed, stale, preview-only, production-active.
