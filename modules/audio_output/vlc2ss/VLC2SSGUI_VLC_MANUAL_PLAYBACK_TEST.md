# VLC2SSGUI + VLC Locked-Screen Playback Test

This runbook verifies `VLC2SSGUI.app` and the stable
`/Applications/VLC.app` while the Mac may be at the lock screen.

The locked-screen version is intentionally evidence-first and click-free.
macOS Accessibility, mouse movement, screenshots of app windows, and visible
menu interaction are not reliable while the display is locked. The locked run
therefore uses process state, explicit VLC launch arguments, app logs,
telemetry JSON, local Music-library tracks, and optional human listening notes.
Visible UI and visible meter checks are moved into a short unlocked addendum.

## Scope

- Prove that `VLC2SSGUI.app` starts, logs, remains stable, and observes VLC2SS
  provider state where available.
- Prove that stable `/Applications/VLC.app` is launched with explicit external
  VLC2SS overlay paths.
- Play real local Music-library tracks through VLC in safe attach mode.
- Test meter data under lock screen by reading telemetry, not by relying on
  screenshots of visible bars.
- Record human audible proof if a person can hear the system/listening output
  while the screen is locked. If no person is listening, mark audio proof
  `deferred`, not `pass`.
- Keep physical CoreAudio/Sonic Sphere output gated. Do not enable physical
  output from a locked session unless a fresh machine-readable probe result
  already approves the exact selected route.

This is not an install or packaging test. `/Applications/VLC.app` must remain a
pristine executable source.

## Hard Boundaries

- Do not copy VLC2SS plugins, Lua files, renderer assets, helper binaries, or
  plugin caches into `/Applications/VLC.app`.
- Launch VLC2SS only through explicit external paths:
  `VLC_PLUGIN_PATH`, `VLC_DATA_PATH`, and `VLC2SS_TELEMETRY_HELPER`.
- Use the stable desktop VLC baseline, currently VLC `3.0.23`.
- Do not use `build-v2`, VLC `4.x`, or any VLC `4.0.0-dev` artifact as an
  installable app target.
- Use real files already present under `~/Music` for playback proof.
  Synthetic fixtures may be used only as preflight sanity checks.
- Do not publish, copy, or redistribute media. Evidence may include only track
  path, format, duration, channel count, and playback position.

## Lock-Screen Rules

When the screen is locked:

- Do not depend on `System Events` click targets.
- Do not treat screenshots as app-window proof. A screenshot may only prove
  that the screen was locked.
- Do not mark visible meter movement as pass or fail from a locked screenshot.
- Do not use VLC visible controls as the primary transport path.
- Use direct process launches that match the GUI safe-attach launch contract.
- Keep `VLC2SSGUI.app` running during playback so its logs and provider
  observation can be captured.
- Record `automation=locked-headless`.

Any requirement that needs visible app interaction becomes `unlocked-addendum`
unless the Mac is unlocked during that part of the run.

## Evidence Setup

Create one evidence folder per run:

```sh
OUT="$(extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh init)"
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh preflight "$OUT"
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh music "$OUT"
```

The evidence folder must contain:

- `notes.md` with run ID, paths, cycle table, lock-screen state, and human
  listening fields.
- `preflight.txt` with VLC version, process list, Accessibility status,
  default audio device inventory, app bundle paths, and overlay existence.
- `music-candidates.tsv` with local Music-library candidate files and `afinfo`
  summaries where available.
- `screenshots/`, `telemetry/`, `logs/`, and `cycles/` subfolders.

Append this lock-screen header to `notes.md` before starting cycles:

```text
Run mode: locked-headless
Screen state: locked / unlocked / mixed
Audible listener present: yes/no
Expected listening output:
Default system output:
VLC launch path: direct-safe-attach-equivalent
Visible UI addendum required: yes
```

## Preflight

1. Verify app/process state:

   ```sh
   pgrep -fl "VLC|VLC2SSGUI" || true
   /Applications/VLC.app/Contents/MacOS/VLC --version | head -n 1
   find /Applications/VLC.app/Contents/MacOS -iname '*vlc2ss*' -print
   ```

   Expected: VLC reports `3.0.23`, and the `find` command prints nothing.

2. Verify overlay pieces:

   ```sh
   test -f build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib
   test -d build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share
   test -x build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump
   test -d extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app
   ```

3. Record UI automation status but do not require it for the locked run:

   ```sh
   osascript -e 'tell application "System Events" to UI elements enabled'
   ```

   If `true`, keep recording it as a fact. It still does not make UI clicking
   reliable while the session is locked.

4. Select 5-8 real Music-library files from `music-candidates.tsv`. Prefer:

   - one short track under 3 minutes;
   - one long track over 5 minutes;
   - one stereo lossless file if present;
   - one compressed AAC/MP3 file if present;
   - one track with a quiet intro;
   - one track with obvious stereo content.

## Locked Launch Contract

For each playback cycle, launch the GUI app first, then launch VLC through the
safe-attach equivalent command.

Launch or refresh `VLC2SSGUI.app`:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh launch-gui "$OUT"
```

Launch VLC with one selected real track:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh launch-vlc-safe-track "$OUT" "/path/to/music-file"
```

This direct launch is acceptable under lock screen only because it must match
the GUI's safe attach contract:

```sh
VLC_PLUGIN_PATH=build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins
VLC_DATA_PATH=build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share
VLC2SS_TELEMETRY_HELPER=build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump
/Applications/VLC.app/Contents/MacOS/VLC --aout=vlc2ss --vlc2ss-output=null TRACK
```

Record any divergence between this command and the launcher code as a failure
or follow-up. Under lock screen, do not require the `Settings -> VLC Launcher ->
Launch Safe Attach` button to be clicked; that specific button path belongs to
the unlocked addendum.

## Meter Test Under Lock Screen

Meters must still be tested. The locked-screen run tests meter data and meter
state, not visible pixels.

For every playback cycle, save telemetry at these points:

- `start`: before VLC launch or before track playback.
- `playing-2s`: about two seconds after VLC starts playing.
- `playing-10s`: about ten seconds after VLC starts playing.
- `after-stop`: after VLC quits or playback stops.

Use:

```sh
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N playing-2s
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N playing-10s
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N after-stop
```

Record these meter facts from each telemetry JSON:

- provider status and provider ID;
- rendered frame count or equivalent playback progress counter;
- input channel count;
- output channel count;
- monitor channel count when present;
- input peak/RMS activity;
- renderer/output peak/RMS activity;
- monitor peak/RMS activity when present;
- clip flags;
- level drops;
- underruns;
- overruns;
- file-ring overruns.

Meter pass criteria under lock:

- Idle telemetry is `no_provider` or inactive, and meter arrays are empty or
  explicitly inactive.
- During real track playback, input levels show nonzero movement within two
  seconds when a provider is active.
- Renderer/output levels show nonzero movement when the renderer is active.
- Monitor levels move only when monitor output is active; they must not be
  copied blindly from renderer/output levels.
- After VLC exits, provider state and meter data return to inactive/stale
  honestly.
- Nonzero level drops, underruns, overruns, or file-ring overruns are recorded
  with cycle number, track path, and playback position.

Do not infer physical speaker output from any meter. Meters prove software
signal activity only. Human listening or a separate capture path is required for
audio-output proof.

## Optional Meter Model Tests

If this is a build-validation run, run the meter-focused GUI tests once before
the cycle loop:

```sh
swift test --package-path extras/vlc2ss/vlc2ssgui --filter VUMeter
swift test --package-path extras/vlc2ss/vlc2ssgui --filter TelemetrySnapshot
```

If filter names drift, run:

```sh
swift test --package-path extras/vlc2ss/vlc2ssgui
```

Record whether meter tests pass, fail, or are skipped. These tests are not a
substitute for live telemetry during real-track playback.

## Ten-Cycle Locked Loop

Use one row per cycle in `notes.md`. For every cycle, save:

- before/after process list;
- GUI launch result and log tail;
- VLC launch PID and process path;
- VLC command-line environment facts;
- telemetry JSON at start, during playback, and after stop;
- selected track path and `afinfo` summary;
- meter verdicts from telemetry;
- human listening verdict if a listener is present:
  `heard=yes/no/deferred`, output device, approximate volume, glitches.

Cycle matrix:

1. Baseline safe attach, first track, no settings changes.
2. Quit VLC only, relaunch direct safe attach, replay first track.
3. Use second track and compare input/output meter activity to cycle 1.
4. Use third track and verify quiet-intro meter behavior if available.
5. Use fourth track and record current system/listening output inventory.
6. Quit both apps, relaunch both, verify provider returns from idle to active.
7. Safe attach stress: relaunch VLC twice while leaving `VLC2SSGUI.app` alive.
8. Full app stress: quit both apps, relaunch GUI, relaunch VLC, verify meters.
9. Long-track run: capture telemetry at 2s, 10s, and at least 60s if practical.
10. Final clean launch with a different track, final telemetry and log closeout.

Physical mode cycles from the unlocked plan are not executed while locked unless
a fresh machine-readable probe approval exists for the exact output route. If
that approval is not available, record `physical_mode=deferred_locked`.

Per-cycle steps:

1. Start the cycle:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh cycle-start "$OUT" N
   ```

2. Quit apps from the previous cycle:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh quit-apps "$OUT"
   ```

   If this is a VLC-only restart cycle, quit or kill only VLC and leave
   `VLC2SSGUI.app` running. Record that divergence.

3. Launch `VLC2SSGUI.app` and capture process/log proof:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh launch-gui "$OUT"
   sleep 3
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N gui-launched
   ```

4. Launch VLC safe attach with the selected track:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh launch-vlc-safe-track "$OUT" "/path/to/music-file"
   sleep 2
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N playing-2s
   sleep 8
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N playing-10s
   ```

5. If a human listener is present, record:

   ```text
   heard=yes/no
   output_device=
   approximate_volume=
   glitches=
   notes=
   ```

   If nobody can listen during the locked run, record `heard=deferred`.

6. Stop or quit VLC, then capture after-stop state:

   ```sh
   osascript -e 'tell application "VLC" to quit' >/dev/null 2>&1 || true
   sleep 3
   pkill -x VLC >/dev/null 2>&1 || true
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh snapshot "$OUT" N after-stop
   ```

7. End the cycle:

   ```sh
   extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh cycle-end "$OUT" N
   ```

## Unlocked Visual Addendum

Run this short addendum later when the desktop is visible. It validates the UI
claims that cannot be tested under lock screen.

1. Launch `VLC2SSGUI.app`.
2. Confirm `Main` idle state is honest: no active provider and no fake meter
   movement.
3. Open `Settings -> VLC Launcher`, click `Refresh`, then click
   `Launch Safe Attach`.
4. Bring VLC forward, open one real Music-library track, and start playback.
5. Return to `VLC2SSGUI -> Main` and screenshot:
   - input meters;
   - renderer/output meters;
   - monitor meters when active;
   - stale/inactive state after VLC quits.
6. Open meter settings and test at least:
   - meter style;
   - response mode;
   - `0 VU Reference`;
   - monitor trim;
   - Sonic Sphere trim;
   - VU element size;
   - VU size ratio;
   - VU outline weight;
   - channel label gap.
7. Confirm meter controls change appearance or response without freezing live
   meter updates and without text/layout overlap.
8. Open `Diagnostics`, refresh installed renderers, run route test only when a
   provider is active, and copy diagnostics if available.

The unlocked addendum can be one or two tracks. It does not need to repeat all
10 locked cycles unless the locked telemetry run found stale meter behavior.

## Pass Criteria

Locked-screen pass:

- `VLC2SSGUI.app` launches and remains stable across the cycle loop.
- VLC launches from `/Applications/VLC.app/Contents/MacOS/VLC` and reports the
  stable desktop baseline.
- `/Applications/VLC.app` remains pristine.
- VLC runs with explicit `VLC_PLUGIN_PATH`, `VLC_DATA_PATH`, and
  `VLC2SS_TELEMETRY_HELPER`.
- Safe attach is the default playback mode.
- Real Music-library tracks are used.
- Telemetry shows provider and meter state honestly: inactive at idle, active
  during playback, inactive/stale after quit.
- Input, renderer/output, and monitor meter telemetry are evaluated separately.
- No physical-output claim is made from software meter movement alone.

Full operator pass additionally requires:

- Human listener hears audio from the expected system/listening output on every
  cycle marked `heard=yes`.
- Unlocked visual addendum confirms visible meters move during playback and
  stop or become inactive after VLC exits.
- Renderer/settings changes either apply cleanly or produce clear
  restart/diagnostic messages.
- Physical mode is enabled only after a successful route probe.

## Failure Classification

- `locked_screen`: visible UI interaction or visible screenshots are blocked by
  the lock screen.
- `stable_vlc_missing`: `/Applications/VLC.app` is missing or is not the
  stable desktop baseline.
- `vlc_app_contaminated`: `/Applications/VLC.app` contains VLC2SS payload.
- `overlay_missing`: plugin, data root, Lua extension, or telemetry helper is
  absent.
- `gui_missing`: `extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app` is absent.
- `launch_failure`: either app does not launch or relaunch cleanly.
- `provider_missing`: VLC starts but VLC2SS telemetry never publishes a live
  provider.
- `meter_backend_inactive`: provider is active but live input/output telemetry
  never shows movement during real-track playback.
- `meter_stale`: telemetry remains active after VLC exits, or stale levels are
  presented as current.
- `monitor_meter_alias`: monitor meters mirror renderer/output levels without
  monitor output being active.
- `audio_not_heard`: a human listener is present, VLC appears to play, but no
  audio is heard from the expected output.
- `audio_deferred_locked`: no human listener was present during the locked run.
- `physical_deferred_locked`: physical route probe or physical enablement
  requires unlocked UI or a missing machine-readable approval.
- `physical_gate_bypass`: physical output becomes enabled without a fresh
  approved route probe.

## Failure Data To Gather

For every failure, save:

- screenshot if available, even if it only proves the screen is locked;
- exact app PIDs and process paths;
- VLC launch command and environment values;
- VLC2SSGUI log tail from `~/Library/Logs/VLC2SSGUI/VLC2SSGUI.log`;
- telemetry helper JSON at start, playing, and after stop;
- current default output device;
- track path, format, duration, channel count, and playback position;
- whether VLC process still exists;
- whether provider telemetry exists;
- whether input/output/monitor meter telemetry moved;
- whether audio was actually heard or deferred;
- whether the failure survived app relaunch.

## Closeout

Append this block to `notes.md`:

```text
Result: PASS / FAIL / PARTIAL
Run mode: locked-headless / mixed / unlocked
Screen state:
VLC version:
VLC2SSGUI bundle:
Overlay plugin:
Overlay data:
Telemetry helper:
Music tracks tested:
Cycles completed:
Cycles with provider:
Cycles with moving input telemetry:
Cycles with moving renderer/output telemetry:
Cycles with moving monitor telemetry:
Cycles with heard audio:
Cycles with audio deferred:
Visible UI addendum completed: yes/no
Visible meter addendum completed: yes/no
Physical mode attempted: yes/no
Physical mode reason:
Main blocker:
Human follow-up:
```
