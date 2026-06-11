# VLC2SSGUI Two-Stage Output Release Notes

Date: 2026-06-11

## Summary

VLC2SSGUI now launches VLC in a safe attach mode by default. The first-stage
launch attaches the `vlc2ss` plugin with `--vlc2ss-output=null` and does not
open a physical CoreAudio device.

Physical CoreAudio output is now a second-stage action. Operators must probe the
selected Output 2 route before VLC2SSGUI enables the physical launch mode. The
gate checks the active profile against the latest probe facts, including device
UID, channel range, output channel capacity, nominal sample rate, format facts,
and buffer layout. If the probe fails, the GUI keeps VLC in safe attach mode and
shows the diagnostic instead of attempting CoreAudio output.

## Upgrade Guidance

Upgrade VLC2SSGUI before using physical CoreAudio output. The updated GUI avoids
premature CoreAudio startup on machines where the selected output device is
missing, set to system default, under-channelled, running the wrong sample rate,
or otherwise incompatible with the production route.

## Operator Flow

1. Launch VLC from VLC2SSGUI in safe attach mode.
2. In Settings, choose the Output 2 Sonic Sphere device and channel range.
3. Click `Probe Route`.
4. Use `Enable Physical` only after the probe passes.

The physical launch passes:

```text
--aout=vlc2ss
--vlc2ss-output=coreaudio
--vlc2ss-enable-coreaudio-output
--vlc2ss-enable-physical-monitor-output
```

Safe attach remains:

```text
--aout=vlc2ss
--vlc2ss-output=null
```

## Validation

Automated validation:

```sh
swift test --package-path extras/vlc2ss/vlc2ssgui
scripts/verify-stable-vlc-baseline.sh --require-pristine-app
```

Hardware validation still requires an operator on a machine with the intended
CoreAudio device connected. Passing unit tests and a successful route probe are
not the same thing as physical Sonic Sphere sound proof.

`/Applications/VLC.app` remains a pristine executable source. VLC2SSGUI loads
the plugin through explicit environment variables such as `VLC_PLUGIN_PATH` and
`VLC_DATA_PATH`; do not install VLC2SS payloads into the VLC app bundle.
