# VLC2SS 20-Minute Supervised Meter Playback Test Plan

Date: 2026-06-11

Purpose: run a compact but varied self-test of the `vlc2ss` meter, telemetry,
GUI, and renderer-control paths after the JUCE-style metering work package.

This is not full headless regression. It is a supervised runtime smoke that may
use local GUI automation, screenshots, telemetry snapshots, process evidence,
and operator-visible clicks when the macOS session exposes the app window. It
must not claim physical Sonic Sphere output proof unless a human explicitly
confirms the hardware route.

## Scope

Target duration: 20 minutes.

Primary questions:

- Does `VLC2SSGUI` launch and stay responsive?
- Does VLC safe attach load `vlc2ss` from the external overlay, not from inside
  `/Applications/VLC.app`?
- Does telemetry become active during real music playback?
- Do input, monitor, and Sonic Sphere analysis meters move smoothly without
  obvious starvation, flicker, or stale-state behavior?
- Does the renderer control path tolerate switching renderer mode while audio is
  active?
- Do Diagnostics and Settings remain usable while playback and meter updates are
  active?
- Do several different musical signal types produce plausibly different meter
  behavior?

Out of scope:

- Proving audible multichannel output to Sonic Sphere hardware.
- Proving Dante Virtual Soundcard routing.
- Claiming visual correctness if the session is locked and screenshots/UI
  automation cannot see the app.
- Modifying `/Applications/VLC.app`.
- Packaging, signing, or install work.

## Required Evidence

Use a fresh evidence directory:

```sh
OUT="$(extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh init)"
```

Capture at minimum:

- `preflight.txt`
- `music-candidates.tsv`
- process snapshots before, during, and after playback
- telemetry JSON for every playback cycle
- screenshots for every GUI cycle when screenshot capture is available
- `VLC2SSGUI.log` tails during the run
- VLC launch logs from `/tmp/vlc2ss-vlc-safe-track-launch.log`
- final summary notes in `$OUT/notes.md`

All evidence should distinguish these proof lanes:

- `gui_visible`: screenshots and UI clicks were possible.
- `gui_blocked`: the app process existed, but the window/buttons were not
  visible to automation.
- `telemetry_active`: `vlc2ss-telemetry-dump --json --once` reported an active
  provider.
- `telemetry_missing`: VLC was alive but telemetry remained `no_provider`.
- `safe_attach_only`: `--vlc2ss-output=null`; no physical CoreAudio output proof.

## Preflight, 0:00-3:00

1. Initialize evidence:

   ```sh
   OUT="$(extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh init)"
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh preflight "$OUT"
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh music "$OUT"
   ```

2. Verify the stable VLC boundary:

   ```sh
   scripts/verify-stable-vlc-baseline.sh --require-pristine-app
   ```

   Required result:

   - `/Applications/VLC.app` reports VLC `3.0.23`.
   - `stable_vlc_app_pristine=1`.
   - No `vlc2ss` payload appears inside the live app bundle.

3. Verify build/test sanity before runtime:

   ```sh
   ninja -C build-tests-v2 test/test_modules_audio_output_vlc2ss
   ./build-tests-v2/test/test_modules_audio_output_vlc2ss
   swift test --package-path extras/vlc2ss/vlc2ssgui
   git diff --check
   ```

   Required result:

   - All tests pass.
   - `git diff --check` is clean.

4. Choose music from `$OUT/music-candidates.tsv`.

   Pick at least eight tracks if available:

   - transient-heavy rock, funk, or drums
   - dense full-band mix
   - bass-heavy electronic or hip-hop
   - quiet acoustic, piano, or sparse vocal
   - dynamic orchestral, soundtrack, or live recording
   - speech, podcast, or spoken intro if present
   - lossless WAV/AIFF/FLAC if present
   - AAC/M4A/MP3 compressed track
   - any mono or non-stereo source if present
   - any 5.1 or multichannel source if present

   If fewer than eight categories are available, use the most varied local files
   found and record the gap in `$OUT/notes.md`.

## Launch And Idle GUI Check, 3:00-5:00

1. Launch the GUI:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh launch-gui "$OUT"
   sleep 5
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" 0 gui-idle
   ```

2. If the app is clickable/visible, inspect these areas:

   - Main tab loads without a crash.
   - Main tab shows `no_provider` or equivalent idle state before VLC attach.
   - Output 1 Monitor and Output 2 Sonic Sphere sections are visible.
   - Renderer Mode is disabled/read-only while no active provider exists.
   - Settings tab opens.
   - Diagnostics tab opens.
   - VU Options tray can be expanded/collapsed.
   - Meter Floor slider exists and displays a dBFS value.

3. If the app is not visible/clickable, record:

   - process path and PID
   - screenshot result
   - Accessibility result from `preflight.txt`
   - `VLC2SSGUI.log` tail

   Continue the runtime portion as telemetry/process evidence only. Do not
   claim UI click or visual meter results.

## Music Playback Cycles, 5:00-15:00

Run 8 short playback cycles. Each cycle should be 45 to 60 seconds. Cycles 9
and 10 are optional overflow cycles only if setup was fast or a suspected issue
needs immediate reproduction inside the 20-minute window.

Use safe attach unless the operator explicitly requests physical output:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh launch-vlc-safe-track "$OUT" "$TRACK"
```

For each cycle:

1. Start evidence:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh cycle-start "$OUT" "$CYCLE"
   ```

2. Launch the selected track through VLC safe attach.

3. Wait 12 seconds for decode and provider publication.

4. Capture a first snapshot:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" "$CYCLE" active-12s
   ```

5. If telemetry is active, record:

   - provider ID
   - renderer ID
   - backend name
   - sample rate
   - input channel count
   - output channel count
   - rendered frame trend
   - input meter activity
   - monitor meter activity
   - Sonic Sphere analysis meter activity
   - clip/nonfinite counters, if present

6. If GUI is visible, inspect:

   - meters animate continuously at a visible cadence
   - peak holds appear briefly and decay
   - no channel bars get stuck at full height unless telemetry shows sustained
     clipping
   - quiet tracks display lower activity than dense tracks
   - bass-heavy tracks do not make every channel falsely look identical unless
     the selected renderer intentionally does that
   - labels remain readable while meters update
   - tab switching remains responsive

7. Capture a second snapshot around 35 to 45 seconds:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" "$CYCLE" active-40s
   ```

8. End the cycle:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh cycle-end "$OUT" "$CYCLE"
   ```

Cycle mix:

| Cycle | Track Type | Renderer Action | GUI Action |
| --- | --- | --- | --- |
| 1 | dense stereo mix | Automatic | Main tab meter baseline |
| 2 | transient-heavy drums/rock | Automatic | open Settings, change Meter Floor lower |
| 3 | quiet acoustic/vocal | Automatic | change Meter Floor higher, verify lower-level visibility |
| 4 | bass-heavy electronic/hip-hop | All Mono | verify all output analysis channels respond similarly |
| 5 | speech/sparse source | Automatic | switch to Diagnostics and copy/inspect diagnostics |
| 6 | lossless WAV/AIFF/FLAC if available | All Mono then Automatic | verify pending state clears after telemetry confirms |
| 7 | compressed AAC/M4A/MP3 | Automatic then All Mono | verify no crash during active renderer switch |
| 8 | mono/non-stereo/multichannel if available | Automatic | verify input channel labels/counts are plausible |
| 9 | very dynamic soundtrack/orchestral | Automatic | verify peak hold and release behavior |
| 10 | repeat strongest failing category | alternate renderer mode | reproduce or clear suspected issue |

If the renderer-control UI exposes only `Automatic` and `All Mono`, use only
those modes. If additional renderer choices are exposed, include at least one
stereo renderer and one higher-channel renderer, but keep each switch bounded to
one change per cycle so the evidence remains interpretable.

## Click-Around Pass, 15:00-18:00

Only perform this section if the GUI is visible and clickable.

While one track is playing:

1. Main tab:

   - switch Renderer Mode from `Automatic` to `All Mono`;
   - wait for pending state to clear;
   - switch back to `Automatic`;
   - verify transport stays active;
   - verify meters continue updating during and after each switch.

2. VU Options:

   - change Meter Floor to the lowest available value;
   - observe whether quiet meter tails become visible;
   - change Meter Floor to the highest available value;
   - observe whether low-level tails disappear without freezing bars;
   - restore the default or preferred value.

3. Settings:

   - expand and collapse Settings trays;
   - confirm title-only tray headers stay stable;
   - confirm renderer inventory is still visible or discoverable;
   - confirm controls do not resize or overlap while meters are active.

4. Diagnostics:

   - open Diagnostics;
   - click `Copy Diagnostics`;
   - paste into a temporary text destination if possible;
   - verify the text starts with `VLC2SSGUI Diagnostics`;
   - verify it includes telemetry and renderer inventory.

5. Navigation stress:

   - switch Main -> Settings -> Diagnostics -> Main three times;
   - record any app stall, visual overlap, missing meter state, or stale
     renderer mode.

Capture evidence after each major click cluster:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" click renderer-switch
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" click vu-options
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" click diagnostics
```

If the GUI becomes unresponsive, stop clicking and capture:

- process list
- screenshot
- telemetry once
- log tail
- last clicked control
- whether VLC continued playback

## Stale Provider And Shutdown, 18:00-20:00

1. Quit VLC but leave the GUI running.

2. Wait for heartbeat age-out.

3. Capture stale/no-provider evidence:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" 99 stale-provider
   ```

4. Expected:

   - GUI does not continue pretending active transport is live.
   - Telemetry transitions to stale or no-provider.
   - Meters decay or clear rather than staying frozen at arbitrary values.

5. Quit all apps:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh quit-apps "$OUT"
   ```

6. Final process proof:

   ```sh
   pgrep -fl "VLC|VLC2SSGUI" || true
   ```

## Pass Criteria

The run passes if all of these are true:

- Stable VLC baseline remains pristine.
- C and Swift tests pass before runtime.
- VLC safe attach uses external `VLC_PLUGIN_PATH` and `VLC_DATA_PATH`.
- No crash in VLC or `VLC2SSGUI`.
- At least five varied tracks publish active telemetry.
- Input meter behavior differs plausibly across quiet, dense, transient, and
  bass-heavy material.
- Renderer mode can switch at least twice during playback without killing VLC,
  losing telemetry permanently, or leaving the GUI in a stuck pending state.
- Meter Floor changes visibly or numerically alter display range without
  corrupting telemetry.
- Diagnostics copy includes telemetry and renderer inventory.
- Stale-provider behavior is honest after VLC exits.

## Fail Criteria

Classify the run as fail or partial if any of these happen:

- `/Applications/VLC.app` is not pristine.
- VLC cannot launch in safe attach.
- VLC is alive but telemetry stays `no_provider` for every track.
- GUI process starts but exposes no visible/clickable window when the run is
  supposed to include click testing.
- Renderer switch crashes VLC or the GUI.
- Active telemetry is present but meters remain visually dead.
- Meters move but telemetry counters/generations do not advance.
- Output analysis meters are presented as physical Sonic Sphere proof.
- Diagnostics omits provider state or renderer inventory.
- App does not transition honestly to stale/no-provider after playback stops.

## Final Report Template

Write the final run report into:

```text
docs/vlc2ss-20-minute-supervised-meter-playback-results-YYYY-MM-DD.md
```

Use this structure:

```md
# VLC2SS 20-Minute Supervised Meter Playback Results

Date:
Evidence folder:
Tester:
Session state: gui_visible | gui_blocked
Output mode: safe_attach_only | physical_output_human_confirmed

## Verdict

PASS | PARTIAL | FAIL

## Summary

## Tracks Tested

| Cycle | Track | Format | Renderer Mode | Telemetry | GUI Meter Result | Notes |
| --- | --- | --- | --- | --- | --- | --- |

## Renderer Switching

## Meter Floor / Ballistics Observations

## Diagnostics / Settings Observations

## Stale Provider / Shutdown

## Failures Or Anomalies

## Evidence Files

## Follow-Up Work
```

## Stop Rules

Stop immediately and preserve evidence if:

- VLC or GUI crashes repeatedly.
- A command attempts to modify `/Applications/VLC.app`.
- A physical output route is selected without explicit operator approval.
- UI automation starts sending clicks to the wrong app.
- Telemetry says `no_provider` across the first three distinct music files.
- The app becomes unresponsive and cannot be cleanly quit.
