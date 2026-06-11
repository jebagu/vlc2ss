# VLC2SSGUI No-Sound / Enable Physical Disabled Issue

Date: 2026-06-11
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`
Reporter: user live desktop session
Status: needs engineering review

## User-Visible Symptom

The user opened `VLC2SSGUI` and VLC, expected sound, but no audio was heard.
When told to use **Enable Physical**, the user reported:

```text
"enable physical" is grayed out
```

This is currently confusing because the app appears launched and VLC is open,
but the available launch path is still safe attach, which intentionally produces
no physical CoreAudio output.

## Confirmed Runtime Evidence

Process inspection at approximately `23:21-23:28` local time showed:

```text
/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss/extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app/Contents/MacOS/VLC2SSGUI
/Applications/VLC.app/Contents/MacOS/VLC --aout=vlc2ss --vlc2ss-output=null
```

Important interpretation:

- `--aout=vlc2ss` means VLC selected the VLC2SS audio-output module.
- `--vlc2ss-output=null` means VLC2SS is in safe attach mode.
- Safe attach is supposed to attach the plugin without opening a physical
  CoreAudio output device.
- Therefore, this exact live VLC command line is not expected to make sound
  through speakers, Dante Virtual Soundcard, or Sonic Sphere hardware.

Telemetry dump from `./build-v2/bin/vlc2ss-telemetry-dump --json --once`
reported:

```json
{
  "status": "no_provider",
  "provider_id": "",
  "writer_pid": 0,
  "backend_name": "",
  "production_route_state": "",
  "monitor_route_state": "",
  "backend_physical_proof": 0,
  "monitor_backend_physical_output_enabled": 0,
  "error": "no provider found"
}
```

Important interpretation:

- The GUI had no live provider to control or probe at the moment checked.
- The app therefore could not complete a production-route probe.
- With no approved probe, **Enable Physical** remained disabled.

## Relevant Current UI Logic

`SettingsTabView` disables **Enable Physical** when any of these are true:

```swift
.disabled(
    isLaunchingVLC ||
        launcherState.launchTarget == nil ||
        !physicalOutputDecision.isApproved
)
```

`physicalOutputDecision` is derived from:

```swift
VLC2SSPhysicalOutputProbeGate.evaluate(
    profile: activeProfile,
    probe: productionProbeResult
)
```

`VLC2SSPhysicalOutputProbeGate` rejects physical output unless all of the
following are true:

- the active profile route contract validates;
- production CoreAudio device UID is set to a real device, not unset/system
  default/empty;
- production channel count is `31` or `32`;
- production route probe has run;
- probe is ready;
- probe device UID matches the active profile device UID;
- probe channel start/count match the active profile;
- selected device exposes enough output channels;
- selected device is running at `48 kHz`;
- format facts are ready;
- output buffer layout can support the requested production channel count.

This design is intentional and protects the user from opening CoreAudio output
against an invalid route. The problem is that the live user experience does not
make the required sequence obvious enough, and in this session there was no
provider available for the probe path.

## Current Best Diagnosis

This specific no-sound report is not yet evidence of a renderer or CoreAudio
audio-path failure. The confirmed state is:

1. VLC is running in safe attach mode.
2. Safe attach mode intentionally has no physical output.
3. Telemetry reports `no_provider`.
4. **Enable Physical** is disabled because the production-route gate has no
   approved probe.

The immediate issue for review is a launch/probe UX and state-sequencing
problem: the app can leave the operator looking at a running VLC process with no
sound and no enabled physical-output action, without making the blocking
condition actionable enough.

## Expected Operator Sequence

The intended sequence appears to be:

1. Select a real multichannel production device under
   **Output 2: Sonic Sphere Device**.
2. Launch VLC in safe attach so the plugin can attach without opening physical
   CoreAudio.
3. Start playback so a VLC2SS provider exists.
4. Run **Probe Route**.
5. If the probe passes, allow **Enable Physical**.
6. Relaunch or switch VLC with physical CoreAudio output arguments:

```text
--aout=vlc2ss
--vlc2ss-output=coreaudio
--vlc2ss-enable-coreaudio-output
--vlc2ss-enable-physical-monitor-output
```

The user expectation was simpler: VLC is open, the app is open, sound should
come out. The UI needs to close that gap.

## Engineering Review Questions

1. Should **Probe Route** be disabled when there is no provider, or should it
   surface a more explicit message such as `Start VLC playback before probing`?

2. Should the **VLC Launcher** tray show the current active launch mode as a
   high-signal state, for example `Safe attach: no physical audio output`?

3. Should **Launch Safe Attach** copy or status text explicitly state that it is
   silent by design?

4. Should the app offer a guided sequence when **Enable Physical** is disabled,
   showing the first failed gate condition from `VLC2SSPhysicalOutputProbeGate`?

5. Should safe attach publish a provider earlier or more consistently, even
   before playback starts, so route probing can be initiated from the GUI before
   the user has to play a track?

6. If a provider only exists during playback, should the UI say `Start playback
   in VLC, then probe route` instead of just `no provider`?

7. Should the GUI distinguish three states more visibly:
   - plugin attached, intentionally silent;
   - provider active, route not probed;
   - physical route approved/ready?

8. Should there be a local monitor/stereo-output path separate from physical
   Sonic Sphere output so a user can hear something while production output
   remains gated?

## Reproduction Snapshot

Observed reproduction path from this session:

1. `VLC2SSGUI` running from repo-local `.build` app bundle.
2. VLC running from `/Applications/VLC.app`.
3. VLC launch arguments include `--aout=vlc2ss --vlc2ss-output=null`.
4. User hears no sound.
5. User sees **Enable Physical** grayed out.
6. Telemetry says `status=no_provider`.

## What Is Not Yet Proven

- No proof yet that physical CoreAudio mode fails after a successful route
  probe.
- No proof yet that Dante Virtual Soundcard or another 31/32-channel production
  device is unavailable or misconfigured.
- No proof yet that the renderer is failing to produce 31-channel output.
- No proof yet that monitor downmix or physical monitor output would fail once
  explicitly enabled.

## Suggested Next Engineering Actions

1. Add a GUI-visible disabled-reason string for **Enable Physical** that reports
   the exact first failing gate condition.

2. Change `no provider` copy near **Probe Route** to an operator action, such as
   `Launch VLC and start playback before probing`.

3. Add a Settings or Diagnostics row showing the active VLC output mode:
   `safe attach / null output` versus `physical CoreAudio`.

4. Add a focused unit test for the disabled-reason view model, covering:
   - no provider;
   - no production device selected;
   - production channel count not `31` or `32`;
   - probe missing;
   - probe ready.

5. Run one live desktop validation pass:
   - select a real 31/32-channel production device;
   - launch safe attach;
   - start playback;
   - confirm provider appears;
   - run **Probe Route**;
   - confirm **Enable Physical** enables or shows a precise rejection reason.

## Current Operator Guidance

Until the UX is improved, the correct interpretation is:

```text
No sound is expected while VLC is launched with --vlc2ss-output=null.
Enable Physical is disabled until the production route probe approves the
selected multichannel CoreAudio device.
```

