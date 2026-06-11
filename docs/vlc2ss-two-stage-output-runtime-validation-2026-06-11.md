# VLC2SS Two-Stage Output Runtime Validation

Date: 2026-06-11

Evidence folder:
`/tmp/vlc2ss-app-playback-20260611-192942`

## Summary

The two-stage code-level checks pass, and `/Applications/VLC.app` remains
pristine. Runtime testing does not reproduce a clean "VLC immediately quits" in
the direct safe-attach launch when the parent shell stays alive. It does expose
a separate failure: VLC can stay alive with `--vlc2ss-output=null` while
`vlc2ss-telemetry-dump --json --once` still reports `no_provider`.

The GUI launch path could not be completed from this session. The rebuilt
`VLC2SSGUI.app` process starts and writes app logs, but Accessibility reports no
frontmost window and zero buttons for process `VLC2SSGUI`, so the
`Settings -> VLC Launcher -> Launch Safe Attach` click path was not measurable.

## Commands Run

```sh
swift test --package-path extras/vlc2ss/vlc2ssgui
extras/vlc2ss/vlc2ssgui/Scripts/build-app-bundle.sh
scripts/verify-stable-vlc-baseline.sh --require-pristine-app
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh init
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh preflight /tmp/vlc2ss-app-playback-20260611-192942
extras/vlc2ss/vlc2ssgui/Scripts/capture-manual-playback-evidence.sh music /tmp/vlc2ss-app-playback-20260611-192942
```

Direct safe attach track used:

```text
/Users/jeremyguillory/Music/Music/Media.localized/Music/Unknown Artist/Unknown Album/Jeremy's burn.2.m4a
```

Track facts from `music-candidates.tsv`:

```text
2 ch, 48000 Hz, aac, estimated duration 188.500000 sec
```

## Passed

- `swift test --package-path extras/vlc2ss/vlc2ssgui` passed: 108 tests,
  0 failures.
- `Scripts/build-app-bundle.sh` rebuilt
  `extras/vlc2ss/vlc2ssgui/.build/VLC2SSGUI.app`.
- `scripts/verify-stable-vlc-baseline.sh --require-pristine-app` confirmed:
  - expected stable VLC version: `3.0.23`;
  - `/Applications/VLC.app` version: `3.0.23`;
  - `stable_vlc_app_pristine=1`.
- Preflight found the external overlay pieces:
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/plugins/libvlc2ss_plugin.dylib`;
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share`;
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/share/lua/extensions/VLC2SS.lua`;
  - `build/vlc2ss-stable-package/VLC.app/Contents/MacOS/bin/vlc2ss-telemetry-dump`.
- Direct safe attach with media stayed alive for 12 seconds and for 35 seconds
  when launched under a wrapper that kept the parent shell alive.
- Verbose VLC logs show VLC loading the external overlay path and selecting the
  `vlc2ss` audio output module with safe attach:

```text
main audio output debug: looking for audio output module matching "vlc2ss": 5 candidates
vlc2ss audio output: VLC2SS: active_profile=/Users/jeremyguillory/Library/Application Support/VLC2SS/active-profile.json
main audio output debug: using audio output module "vlc2ss"
```

## Failed Or Incomplete

- Telemetry stayed `no_provider` while direct safe-attach VLC was alive:

```text
status=no_provider
error=no provider found
```

- The 35-second direct safe-attach log showed playback still around buffering
  rather than a published provider. Relevant log markers:

```text
main playlist debug: starting playback of new item
main input debug: `file:///.../Jeremy%27s%20burn.2.m4a' successfully opened
main playlist debug: reusing audio output
main input debug: Buffering 27%
```

- An isolation run with `--no-media-library` exited before 20 seconds with
  wait status `1`, still with telemetry `no_provider`. The log again shows
  `vlc2ss` selected as the audio output and the file opened, but no provider
  publication before exit.
- The helper command
  `capture-manual-playback-evidence.sh launch-vlc-safe-track` reported an early
  disappearance when sampled later. A wrapper launch using the same VLC
  arguments stayed alive, so the helper's fire-and-exit background launch is not
  reliable proof of VLC quitting.
- The GUI click path was blocked. `VLC2SSGUI.app` launched and logged startup,
  but Accessibility returned:

```text
frontmost=false
windows=
buttons=0
```

## Classification

Current result: `PARTIAL / FAIL`

The original "VLC quits immediately" suspicion is not proven for direct safe
attach. The better-supported failure is:

```text
provider_missing_while_safe_attach_vlc_alive
```

The GUI path remains:

```text
gui_window_unavailable_in_current_session
```

The `--no-media-library` isolation path is:

```text
safe_track_exit_status_1_before_provider
```

## Next Implementation Target

Do not start with CoreAudio. The current evidence does not show CoreAudio/HAL
activity during safe attach. Start by instrumenting or fixing provider
publication in the VLC `vlc2ss` audio-output module:

1. Add explicit stable-VLC-3 logging at provider creation/open/start/flush/close.
2. Confirm whether provider publication is tied to audio-output `Start` versus
   audio-output module construction.
3. Re-run the direct `--no-media-library --aout=vlc2ss --vlc2ss-output=null`
   path and require `vlc2ss-telemetry-dump --json --once` to report an active
   provider while VLC is alive.
4. After provider publication is proven, return to the GUI path and resolve why
   the rebuilt `VLC2SSGUI.app` process exposes no visible window/buttons in the
   current automation session.

