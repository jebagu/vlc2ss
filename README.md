# VLC2SS

VLC2SS is a standalone source package for a custom VLC audio-output module and
operator GUI. It renders VLC multichannel audio into Sonic Sphere renderer
layouts, publishes lightweight meter telemetry, and can optionally forward audio
to a validated CoreAudio output path.

This repository intentionally does not vendor VLC and does not carry VideoLAN
Git history. VLC is an external dependency. Build and install work must target a
matching stable VLC desktop source/build tree, currently VLC 3.0.23.

## Repository Layout

- `modules/audio_output/vlc2ss.c` - VLC audio-output module entrypoint.
- `modules/audio_output/vlc2ss/` - renderer, backend, telemetry, CoreAudio, and
  smoke-test support code.
- `extras/vlc2ss/vlc2ssgui/` - SwiftPM macOS operator GUI and tests.
- `share/lua/extensions/VLC2SS.lua` - VLC Lua monitor extension.
- `docs/` - validation notes, release notes, and work-package records.
- `scripts/` - repo-level helper scripts.
- `test/modules/audio_output/vlc2ss.c` - focused VLC2SS test harness.

## VLC Dependency Boundary

VLC2SS is an overlay for VLC, not a fork of VLC. Keep `/Applications/VLC.app`
pristine and load development builds through explicit paths such as
`VLC_PLUGIN_PATH` and `VLC_DATA_PATH`.

Before packaging or install work, verify the stable baseline from a full VLC
checkout:

```sh
scripts/verify-stable-vlc-baseline.sh --require-source --source /path/to/vlc-3.0.23
```

To stage this package into a local VLC source tree for build work:

```sh
scripts/stage-vlc2ss-overlay.sh --vlc-source /path/to/vlc-3.0.23
```

Use `--mode symlink` for local development or `--dry-run` to inspect the files
that would be staged.

## GUI Validation

Run the Swift GUI test suite from the repository root:

```sh
swift test --package-path extras/vlc2ss/vlc2ssgui
```

The GUI defaults to safe attach mode. Physical CoreAudio output must be gated by
the production-route probe before launch.
