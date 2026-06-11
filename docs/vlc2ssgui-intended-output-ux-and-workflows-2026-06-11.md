# VLC2SSGUI Intended Output UX And Workflows

Date: 2026-06-11
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`
Status: proposed UX/workflow specification for engineering review
Related issue:
`docs/vlc2ssgui-physical-output-gate-no-sound-issue-2026-06-11.md`

## Purpose

`VLC2SSGUI` should make the audio-output state obvious to an operator who is
trying to answer one practical question:

```text
Will I hear sound, and if not, what exact step is blocking it?
```

The app keeps the safety model internally, but the operator should not have to
sequence attach, probe, or enable actions. The intended UX is one normal
**Start VLC2SS** action, local monitor audio first, live meters throughout, and
automatic Sonic Sphere activation only when Output 2 is safe.

## Output Concepts

### Output 1: Listen Locally

Purpose:

- local operator confidence;
- stereo/downmixed monitoring;
- quick answer to "is anything playing?";
- main testing mode when production output is not configured.

Expected default:

- `System Default`;
- 2-channel monitor route;
- may be Mac speakers, display speakers, headphones, or another normal local
  device.

Operator meaning:

```text
This is what the person at the computer hears locally.
```

### Output 2: Sonic Sphere

Purpose:

- production multichannel route;
- Sonic Sphere/Dante Virtual Soundcard output;
- 31- or 32-channel renderer output.

Expected default:

- auto-select `Dante Virtual Soundcard` if present;
- otherwise `not set`.

Operator meaning:

```text
This is the multichannel production route. It comes online automatically when
selected and validated.
```

### Normal Start

Purpose:

- start VLC2SS once;
- open Output 1 local monitor whenever valid;
- publish telemetry/control when a provider exists;
- keep Output 2 guarded until it validates.

Launch arguments:

```text
--aout=vlc2ss
--vlc2ss-output=coreaudio
--vlc2ss-enable-coreaudio-output
--vlc2ss-enable-physical-monitor-output
```

Operator meaning:

```text
VLC2SS is running. Local monitor audio should work; Sonic Sphere activates
when Output 2 is valid.
```

### Guarded Production Output

Purpose:

- validate and open the selected production CoreAudio route;
- fail closed for Output 2 only;
- never stop Output 1 local monitor or meters when Output 2 is missing/invalid.

Operator meaning:

```text
Sonic Sphere is active only when the validated production route is open.
```

## Primary Workflow: First-Run / No Production Device

Initial condition:

- Output 2 is `not set`, or no Dante/Sonic Sphere device is available.

Expected visible state:

- Output 1: `System Default` or selected local monitor device.
- Output 2: `not set`.
- **Start VLC2SS** is available if a valid VLC target exists.
- local monitor playback and all VU meters work during active playback.
- Sonic Sphere state says `Output 2 not selected`.

Required operator copy:

```text
Local monitor active. Sonic Sphere output not selected.
```

If the app can detect that no multichannel device is present:

```text
No Sonic Sphere output device found. Connect Dante Virtual Soundcard or choose a
31/32-channel CoreAudio device.
```

Expected action:

1. User opens Settings.
2. User selects **Output 2: Sonic Sphere Device**.
3. App invalidates any previous production approval.
4. App checks Output 2 automatically when playback/provider state allows it.
5. Sonic Sphere activates automatically if the route validates.

## Primary Workflow: Local Monitoring Only

Goal:

- user wants to hear ordinary local playback and inspect all meters without
  enabling Sonic Sphere production output.

Expected behavior:

- user can select Output 1;
- user can leave Output 2 as `not set`;
- local audible monitor output definitely works while Output 2 is `not set`;
- this is a first-class testing mode, not a degraded fallback;
- app should clearly indicate that Sonic Sphere physical output is not enabled;
- local monitor availability should not imply production output readiness;
- all VU meters remain active and meaningful when playback is active, regardless
  of whether Output 2 is selected, probed, or physically enabled.

Required visible distinction:

```text
Local monitor active. Sonic Sphere output not selected.
```

Required invariant:

```text
Output 1 audio and all VU meters must work in every valid configuration,
including when Output 2 is not set and physical output is disabled.
```

Engineering note:

Do not couple local audible monitoring or meter publication to production
physical-output readiness. Output 2 controls Sonic Sphere production output
only. It must not be required for local listening, input meters, rendered-output
meters, monitor meters, or diagnostics meters during playback.

## Primary Workflow: Start Once, Auto-Activate

Goal:

- start local monitoring immediately and bring Sonic Sphere online
  automatically when safe.

Expected sequence:

1. User clicks **Start VLC2SS**.
2. App launches VLC with monitor output enabled and production output guarded.
3. User starts playback in VLC if needed.
4. App shows:

```text
Local monitor active.
```

5. App detects provider.
6. App checks Output 2 automatically if Output 2 is selected.
7. App shows:

```text
Checking Sonic Sphere output.
```

8. If Output 2 validates, Sonic Sphere activates.
9. App shows:

```text
Sonic Sphere active.
```

If Output 2 does not validate, local monitor continues and the app shows the
single required fix:

```text
Set Output 2 to 48 kHz.
```

Expected invariant:

There are no operator-facing **Safe Attach**, **Probe Route**, or
**Enable Physical** actions.

## Case Handling Matrix

| Case | Detection | User-facing state | Enabled actions | Disabled reason |
| --- | --- | --- | --- | --- |
| No VLC target | `launcherState.launchTarget == nil` | VLC 3.0.23 package missing or unavailable | Refresh | Launch disabled: VLC target not found |
| Output 2 not selected | production UID is `not-set`, empty, or system default | Local monitor active; Sonic Sphere output not selected | Select device, local monitor playback | Sonic Sphere blocked: select Output 2 |
| Output 2 unavailable | selected UID not in current device inventory | Local monitor active; previous device unavailable | Select another device | Sonic Sphere blocked: selected device unavailable |
| Channel count invalid | production channel count not `31` or `32` | Local monitor active; Output 2 route invalid | Adjust route | Sonic Sphere blocked: invalid production channel count |
| Route overlap | production and monitor ranges overlap on same device | Local monitor active; route overlap | Adjust Output 1 or Output 2 range | Sonic Sphere blocked: route overlap |
| Provider missing | telemetry `status=no_provider` | Ready to start | Start VLC2SS, start playback | Waiting for playback |
| Auto-check running | provider active, Output 2 selected, no current result | Local monitor active; checking Sonic Sphere output | none | Checking Sonic Sphere output |
| Probe device mismatch | probe UID differs from active profile UID | Local monitor active; stale Output 2 check | Select/provide current device | Sonic Sphere blocked: selected device changed |
| Probe channel mismatch | probe start/count differ from profile | Local monitor active; stale Output 2 range | Adjust range | Sonic Sphere blocked: route changed |
| Not enough device channels | route end exceeds device outputs | Local monitor active; not enough Output 2 channels | Select another device/range | Sonic Sphere blocked: not enough output channels |
| Sample rate mismatch | probe sample rate not 48 kHz | Local monitor active; Output 2 not 48 kHz | Fix Audio MIDI Setup | Sonic Sphere blocked: set Output 2 to 48 kHz |
| Format facts missing | probe format facts not ready | Local monitor active; device format unverified | Refresh devices | Sonic Sphere blocked: format facts unavailable |
| Buffer layout incompatible | buffer count/capacity cannot support route | Local monitor active; device buffer incompatible | Select another device | Sonic Sphere blocked: incompatible buffer layout |
| Production active | telemetry confirms production backend stream open | Sonic Sphere active | Diagnostics | none |

## Required Status Rule

The app should expose one primary operator action, **Start VLC2SS**. Every
blocked automatic step must have a visible reason near the current state.

Required rule:

```text
If Sonic Sphere output is not active, the same panel must show the first
blocking condition and the next operator action.
```

Examples:

```text
Sonic Sphere blocked: select Output 2.
Waiting for playback.
Checking Sonic Sphere output.
Sonic Sphere blocked: set Output 2 to 48 kHz.
```

Avoid:

```text
not checked
no provider
unavailable
invalid
```

Those labels are acceptable for diagnostics, but not as the only operator-facing
guidance.

## Intended State Ladder

The GUI should represent output readiness as a ladder, not a binary ready/not
ready flag.

1. **Start**
   - User clicks **Start VLC2SS** once.
   - Output 1 monitor is requested immediately.

2. **Play**
   - Provider must exist.
   - If no provider exists, ask user to start playback.

3. **Monitor**
   - Local monitor audio and meters are active.

4. **Check Output 2**
   - Provider exists.
   - Output 2 is checked automatically if selected.

5. **Activate**
   - Output 2 check passed.
   - Sonic Sphere production stream is open.

6. **Verify**
   - Sonic Sphere active is confirmed from runtime telemetry.
   - Diagnostics should show physical proof and backend state.

## Recommended Panel Copy

### Output 2 Missing

```text
Sonic Sphere output not selected.
Select a 31/32-channel CoreAudio device before probing or enabling physical
output.
```

### Local Monitor Active

```text
Local monitor active.
```

### No Provider

```text
No active VLC2SS provider.
Start VLC2SS and play media.
```

### Checking Output 2

```text
Checking Sonic Sphere output.
```

### Probe Failed: Sample Rate

```text
Output 2 is not running at 48 kHz.
Set the device to 48 kHz in Audio MIDI Setup.
```

### Probe Failed: Channels

```text
Output 2 does not expose enough channels for this route.
Select a 31/32-channel device or adjust the channel range.
```

### Ready

```text
Sonic Sphere ready.
```

### Sonic Sphere Active

```text
Sonic Sphere active.
```

## Workflow Details

### Device Selection

When Output 2 changes:

- preserve the selected device name snapshot;
- invalidate previous production approval;
- show `Checking Sonic Sphere output` when a provider exists;
- keep Output 1 local monitor and meters active;
- never reuse a check from a previous device.

When Output 1 changes:

- preserve the selected device name snapshot;
- validate monitor/production overlap;
- if Output 1 and Output 2 point at the same device, ensure the channel ranges
  do not overlap;
- if they overlap, keep Sonic Sphere blocked and show the overlap reason.

### Startup Defaults

If Dante Virtual Soundcard is present:

- Output 2 may default to Dante Virtual Soundcard;
- the app still must validate Output 2 before marking Sonic Sphere active.

If Dante Virtual Soundcard is absent:

- Output 2 should default to `not set`;
- app should not silently choose System Default for production output;
- app should not allow System Default as a production physical-output route.

Output 1 may default to System Default because it is the local monitor route.

### Provider Availability

If no provider exists:

- do not present the system as physically ready;
- explain that playback is required if that is how providers are created;
- keep diagnostics able to show raw `status=no_provider`.

If provider appears:

- update state to `Provider active`;
- check Output 2 automatically if selected;
- keep local monitor and meters active either way.

If provider disappears:

- mark production approval as stale or unusable;
- show `Provider stopped`;
- do not claim Sonic Sphere active unless runtime telemetry still proves it.

### Output 2 Check Handling

Output 2 validation must be tied to:

- provider ID or process generation;
- selected production device UID;
- production channel start;
- production channel count;
- sample rate;
- format facts;
- buffer layout.

Any change to those facts invalidates the approval.

### Production Activation

Before marking Sonic Sphere active:

- assert selected Output 2 is not `not-set`;
- assert selected Output 2 is not `system-default`;
- assert channel count is `31` or `32`;
- assert the latest validation is approved for the current active profile;
- confirm runtime telemetry shows the production backend stream is open.

After activation:

- show `Sonic Sphere active` only when runtime telemetry confirms
  physical/backend state, not merely because the button was clicked;
- if telemetry cannot confirm production output, keep `Local monitor active`
  plus the missing proof reason.

## Diagnostics Requirements

Diagnostics should expose both operator language and raw facts.

Required rows:

- VLC2SS launch state: `ready`, `starting`, `running`, or `unavailable`;
- provider status: active/stale/no provider;
- Output 1 selected device and channel range;
- Output 2 selected device and channel range;
- local monitor audible state;
- input, rendered-output, and monitor VU meter availability;
- route contract status;
- latest production validation status;
- latest physical-output gate decision;
- first blocking reason for Sonic Sphere output;
- backend physical proof flag;
- monitor physical proof flag.

This preserves engineering detail without forcing the operator to infer state
from raw telemetry alone.

## Acceptance Criteria

1. With Output 2 `not set`, **Start VLC2SS** is still available and the UI says:

```text
Local monitor active. Sonic Sphere output not selected.
```

2. With Output 2 `not set`, Output 1 local monitor playback still works during
   active VLC2SS playback, and all VU meters remain live.

3. With Output 2 set but no provider, the UI says:

```text
Start VLC2SS and play media.
```

4. With provider active and Output 2 selected, validation runs automatically and
   the UI says:

```text
Checking Sonic Sphere output.
```

5. With validation failed due to sample rate, local monitor and meters keep
   working and the UI identifies `48 kHz` as the required fix.

6. With validation passed and runtime production stream open, the UI says:

```text
Sonic Sphere active.
```

7. The UI only says `Sonic Sphere active` when
   runtime telemetry confirms physical backend proof.

8. No operator-facing **Safe Attach**, **Probe Route**, or **Enable Physical**
   controls are present.

9. The user can tell the difference between:
   - local monitor route selected;
   - local monitor audio active;
   - Sonic Sphere production route selected;
   - VLC2SS provider active;
   - production route being checked;
   - Sonic Sphere output active.

10. VU meters work in every output configuration:
    - Output 2 not set;
    - Output 2 selected but not yet validated;
    - Output 2 invalid;
    - physical CoreAudio active.

## Implementation Notes

The current model already provides most of the source facts:

- `ActiveProfile.productionCoreAudioDeviceUID`
- `ActiveProfile.monitorCoreAudioDeviceUID`
- `ActiveProfile.productionOutputChannelStart`
- `ActiveProfile.productionOutputChannelCount`
- `ActiveProfile.monitorOutputChannelStart`
- `ActiveProfile.monitorOutputChannelCount`
- `ActiveProfile.validateRouteContract()`
- `VLC2SSPhysicalOutputProbeGate.evaluate(profile:probe:)`
- telemetry `status`, `provider_id`, backend proof fields, and route states

Recommended implementation shape:

1. Create a small view model that maps profile, telemetry, launcher state, and
   validation result into:
   - state ladder step;
   - primary status text;
   - first blocking reason;
   - allowed actions.

2. Unit-test the view model independently from SwiftUI.

3. Keep raw telemetry strings available in Diagnostics, but use operator copy in
   Main and Settings.

4. Do not weaken the physical-output gate to make Sonic Sphere easier to mark
   active. The change should make the reason visible, not bypass validation.

5. Keep the meter pipeline independent from Output 2 readiness. A missing or
   invalid production device may block Sonic Sphere output, but it must not
   suppress input, rendered-output, monitor, or diagnostics meters while a
   provider is actively publishing playback telemetry.
