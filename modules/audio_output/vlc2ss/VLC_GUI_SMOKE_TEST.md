# VLC2SS Mouse/Screen GUI Smoke Test

This runbook verifies the VLC2SS native audio output plugin through the real
macOS VLC UI without modifying `/Applications/VLC.app`. It intentionally uses
visible VLC windows, menu interaction, screenshots, and the telemetry helper as
a cross-check instead of relying only on headless VLC logs.

Target baseline:

- VLC stable desktop release: `3.0.23`
- Pristine VLC app: `/Applications/VLC.app`
- VLC 4.x builds, including `build-v2`, are deprecated for this smoke path and
  must not be copied into the installed app.
- Native plugin overlay: `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib`
- Lua monitor overlay: `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share/lua/extensions/VLC2SS.lua`
- Telemetry helper overlay: `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump`
- Smoke fixture: `build/vlc2ss-first-smoke/stereo_440_660_1s.wav`

## Evidence Folder

Create one timestamped folder per run:

```sh
RUN_ID="$(date +%Y%m%d-%H%M%S)"
OUT="/tmp/vlc2ss-gui-smoke-$RUN_ID"
mkdir -p "$OUT"
printf 'VLC2SS GUI smoke run: %s\n' "$RUN_ID" > "$OUT/notes.txt"
```

Save every screenshot and command transcript under `$OUT`.

## Preflight

Confirm VLC is the current stable baseline, the live app is pristine, and the
external overlay pieces exist:

```sh
PLUGIN_ROOT="$PWD/build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins"
DATA_ROOT="$PWD/build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share"
HELPER="$PWD/build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump"

/Applications/VLC.app/Contents/MacOS/VLC --version | head -n 1 | tee -a "$OUT/notes.txt"
codesign --verify --deep --strict --verbose=4 /Applications/VLC.app || true
test -z "$(find /Applications/VLC.app/Contents/MacOS -iname '*vlc2ss*' -print)"
test -f "$PLUGIN_ROOT/libvlc2ss_plugin.dylib"
test -f "$DATA_ROOT/lua/extensions/VLC2SS.lua"
test -x "$HELPER"
test -f build/vlc2ss-first-smoke/stereo_440_660_1s.wav
```

Expected:

- Version output includes `VLC media player 3.0.23`.
- The live app contains no VLC2SS payload. Record code-sign output as evidence;
  do not treat official VLC 3.0.23 local code-sign failure as a VLC2SS payload
  failure.
- All `test` commands exit successfully.

Confirm VLC module discovery:

```sh
VLC_PLUGIN_PATH="$PLUGIN_ROOT" \
VLC_DATA_PATH="$DATA_ROOT" \
  /Applications/VLC.app/Contents/MacOS/VLC --list --intf dummy | rg 'vlc2ss|VLC2SS' | tee -a "$OUT/notes.txt"
```

Expected:

```text
vlc2ss                 VLC2SS audio output
```

Confirm the helper has a clean idle state before playback:

```sh
"$HELPER" --json --once \
  > "$OUT/00-telemetry-idle.json" || true
cat "$OUT/00-telemetry-idle.json" | tee -a "$OUT/notes.txt"
```

Expected idle result: `status` is `no_provider`, or the output names no active
provider.

## Accessibility Check

AppleScript can drive VLC menus and buttons only when the current terminal or
Codex host has macOS Accessibility permission.

```sh
osascript -e 'tell application "System Events" to UI elements enabled'
```

Expected: `true`.

If this prints `false`, use the manual checklist sections below and still save
screenshots. Do not treat missing Accessibility permission as a VLC2SS failure;
record it in `$OUT/notes.txt`.

## Screen Capture Helpers

Use full-screen captures for durable evidence:

```sh
screencapture -x "$OUT/01-vlc-initial.png"
screencapture -x "$OUT/02-preferences-vlc2ss-selected.png"
screencapture -x "$OUT/03-monitor-idle.png"
screencapture -x "$OUT/04-monitor-live.png"
```

If the desktop is crowded, use `screencapture -i` and select the VLC window
manually.

## Launch VLC

Quit stale VLC, then launch the pristine app with the external overlay:

```sh
osascript -e 'tell application "VLC" to quit' || true
VLC_PLUGIN_PATH="$PLUGIN_ROOT" \
VLC_DATA_PATH="$DATA_ROOT" \
  /Applications/VLC.app/Contents/MacOS/VLC &
sleep 2
osascript -e 'tell application "VLC" to activate'
screencapture -x "$OUT/01-vlc-initial.png"
```

Manual fallback:

1. Quit VLC.
2. Launch `/Applications/VLC.app/Contents/MacOS/VLC` from Terminal with
   `VLC_PLUGIN_PATH` and `VLC_DATA_PATH` set to the overlay paths.
3. Bring VLC to the front.
4. Capture `01-vlc-initial.png`.

Pass criteria:

- The visible app is VLC 3.0.23 from `/Applications/VLC.app`.
- The live app bundle still contains no VLC2SS payload.

## Select VLC2SS Audio Output

Use VLC Preferences to select the native plugin visibly.

Manual path:

1. Open `VLC` -> `Settings...` or `Preferences...`.
2. Click `Show All`.
3. In the left tree, expand `Audio`.
4. Select `Output modules`.
5. Set `Audio output module` to `VLC2SS audio output`.
6. Click `Save`.
7. Capture `02-preferences-vlc2ss-selected.png` before saving if possible.

AppleScript assist:

```sh
osascript <<'APPLESCRIPT'
tell application "VLC" to activate
tell application "System Events"
  tell process "VLC"
    set frontmost to true
    click menu item "Settings..." of menu "VLC" of menu bar item "VLC" of menu bar 1
  end tell
end tell
APPLESCRIPT
```

If the menu item is named `Preferences...` on the local VLC build, use:

```sh
osascript <<'APPLESCRIPT'
tell application "VLC" to activate
tell application "System Events"
  tell process "VLC"
    set frontmost to true
    click menu item "Preferences..." of menu "VLC" of menu bar item "VLC" of menu bar 1
  end tell
end tell
APPLESCRIPT
```

VLC's advanced Preferences tree is easier to verify by sight than by a stable
accessibility selector. If automated button clicks are unreliable, use the
manual path and keep the screenshot as the proof.

Pass criteria:

- The Preferences window visibly shows `Audio output module` set to
  `VLC2SS audio output`.
- After saving, VLC can be restarted without losing the selection.

Restore note:

- If this machine should return to normal audio after the test, repeat the same
  Preferences path and set `Audio output module` back to the previous value,
  usually `Automatic` or `VLC2SS audio output` replaced by `auhal`.

## Open VLC2SS Monitor Idle

Open the Lua extension without playback first.

Manual path:

1. Bring VLC to the front.
2. Open VLC's `Extensions` menu.
3. Choose `VLC2SS Monitor`.
4. Capture `03-monitor-idle.png`.

AppleScript menu discovery:

```sh
osascript <<'APPLESCRIPT' | tee "$OUT/vlc-menu-items.txt"
tell application "VLC" to activate
tell application "System Events"
  tell process "VLC"
    repeat with mbItem in menu bar items of menu bar 1
      log "MENU: " & name of mbItem
      try
        repeat with mi in menu items of menu 1 of mbItem
          log "  ITEM: " & name of mi
        end repeat
      end try
    end repeat
  end tell
end tell
APPLESCRIPT
```

AppleScript open attempt:

```sh
osascript <<'APPLESCRIPT'
tell application "VLC" to activate
tell application "System Events"
  tell process "VLC"
    set frontmost to true
    set opened to false
    repeat with mbItem in menu bar items of menu bar 1
      try
        repeat with mi in menu items of menu 1 of mbItem
          if name of mi is "VLC2SS Monitor" then
            click mi
            set opened to true
            exit repeat
          end if
        end repeat
      end try
      if opened then exit repeat
    end repeat
  end tell
end tell
APPLESCRIPT
```

Pass criteria:

- A visible `VLC2SS Monitor` window opens.
- The two-sentence explainer is visible.
- Idle status is `No active VLC2SS provider`, `no_provider`, or an equivalent
  no-active-provider state.

## Live Playback Proof

Start playback from the known smoke fixture, refresh the monitor, then compare
visible UI state against telemetry JSON.

Open the fixture from Finder/VLC:

```sh
VLC_PLUGIN_PATH="$PLUGIN_ROOT" \
VLC_DATA_PATH="$DATA_ROOT" \
  /Applications/VLC.app/Contents/MacOS/VLC "$PWD/build/vlc2ss-first-smoke/stereo_440_660_1s.wav" &
sleep 2
osascript -e 'tell application "VLC" to activate'
```

Manual fallback:

1. In VLC, choose `File` -> `Open File...`.
2. Select `build/vlc2ss-first-smoke/stereo_440_660_1s.wav`.
3. Start playback.

Refresh the monitor:

1. Bring the `VLC2SS Monitor` window forward.
2. Click `Refresh`.
3. Capture `04-monitor-live.png`.

Cross-check telemetry while playback is active:

```sh
"$HELPER" --json --once \
  > "$OUT/04-telemetry-live.json"
cat "$OUT/04-telemetry-live.json" | tee -a "$OUT/notes.txt"
```

Pass criteria:

- Visible monitor status is `Active` or otherwise clearly non-idle.
- Visible monitor shows a provider/PID.
- Visible monitor shows `renderer=stereo_2_0` or a renderer selected by the
  current VLC2SS config.
- Visible monitor shows `backend=null`.
- Visible monitor shows `Input` as `2 ch @ 48000 Hz`.
- Visible monitor shows `Output` as `31 ch`.
- `04-telemetry-live.json` agrees on provider/PID, renderer, backend,
  input/output channel counts, and rendered-frame progress.

If the one-second fixture finishes before the monitor refresh, use a longer
local audio file or replay the fixture and refresh immediately. That timing miss
is not a plugin failure unless telemetry never becomes active during playback.

## Pass/Fail Notes

Append a short closeout to `$OUT/notes.txt`:

```text
Result: PASS or FAIL
VLC version:
Automation mode: AppleScript or manual fallback
Accessibility permission: true or false
Plugin selected visibly: yes or no
Monitor idle screenshot: path
Monitor live screenshot: path
Telemetry JSON: path
Observed renderer:
Observed backend:
Observed provider/PID:
Restored previous VLC audio output: yes or no
```

Overall pass requires:

- VLC 3.0.23 is the app under test.
- The external plugin overlay and Lua extension are present.
- `/Applications/VLC.app` remains pristine and contains no VLC2SS payload.
- Preferences can visibly select `VLC2SS audio output`.
- `VLC2SS Monitor` opens in the VLC UI.
- Live playback creates an active provider.
- Visible monitor fields agree with telemetry helper output.

## Failure Classification

- `Accessibility permission denied`: UI automation blocked, but manual
  screenshot testing remains valid.
- `Plugin not listed`: install/cache problem; rerun plugin cache generation for
  the exact installed VLC build.
- `Monitor missing from menus`: Lua extension install/discovery problem; verify
  `VLC2SS.lua` is under `Contents/MacOS/share/lua/extensions`.
- `Monitor opens but stays idle during playback`: plugin activation,
  Preferences selection, or telemetry publication problem; compare VLC logs and
  `vlc2ss-telemetry-dump --json --once`.
- `Telemetry active but monitor stale`: Lua extension refresh/parsing problem;
  capture the live JSON and the stale monitor screenshot together.
