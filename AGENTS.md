# VLC2SS Agent Notes

This file provides repository-specific guidance for AI coding agents, including
GitHub Copilot Agent and Codex, working on the `vlc2ss` project. It defines
policies and conventions that must be followed when modifying or extending the
code.

## About This Repository

`vlc2ss` is a custom audio-output module for VLC that renders multi-channel
audio into spherical harmonic signals and optionally forwards the rendered sound
to a local CoreAudio device for monitoring.

The GUI component, `vlc2ssgui`, launches VLC with the plugin and manages
renderer selection, device probing, and telemetry.

## Local Hosting

- For every locally hosted web project, use a stable project-name path in the
  URL instead of giving the user a bare host and port.
- Preferred local URL shape: `http://127.0.0.1:<port>/<ProjectName>/`
- Prefer readable IPv4 localhost links over bracketed IPv6 URLs.
- Pin each project's dev server port where practical, ideally with strict-port
  behavior, so the local URL stays permanent for that project.
- Record the permanent local URL in this file.
- If a pinned port is occupied, stop the stale server or report the conflict;
  do not silently move the project to a new URL unless the user approves the new
  permanent URL.
- `VLC2SSFlowchart` is pinned to
  `http://127.0.0.1:18075/VLC2SSFlowchart/` and is served from `web/`.

## VLC Release Baseline

- Target the current stable desktop VLC release for distribution and install
  work.
- As of 2026-06-11, the stable desktop baseline and installed
  `/Applications/VLC.app` target are VLC 3.0.23.
- Anything built against VLC 4.x is deprecated for install, packaging, and
  distribution.
- Do not treat this checkout's VLC 4.0.0-dev state, `build-v2`, or any other
  VLC 4.x artifact as an installable plugin source for `/Applications/VLC.app`.
- Treat `/Applications/VLC.app` as a pristine read-only executable source.
  Never copy `vlc2ss` plugins, Lua files, renderer assets, helper binaries, or
  plugin caches into the live app bundle.
- Local and expert validation must load `vlc2ss` through explicit external
  paths such as `VLC_PLUGIN_PATH` and `VLC_DATA_PATH`, or through a staged
  prefix/package image that is not `/Applications/VLC.app`.
- Any plugin install/package plan must build `vlc2ss` against the stable
  desktop VLC source/API/ABI and distribute it with that matching VLC build.
- Run `scripts/verify-stable-vlc-baseline.sh --require-source --source
  /path/to/vlc-3.0.23` before packaging or install work; without a matching
  stable source tree, the deployment build is not ready.
- If VideoLAN publishes a newer stable desktop release, update this section and
  the PRD before continuing packaging or install work.

## General Policies

- Do not modify the system VLC application. `/Applications/VLC.app` must remain
  pristine. Load `vlc2ss` through environment variables, including
  `VLC_PLUGIN_PATH` and `VLC_DATA_PATH`, instead of copying plugin files into the
  VLC bundle.
- Respect the auto-output design. The operator-facing GUI exposes one normal
  action, `Start VLC2SS`; it must not expose manual Safe Attach, Probe Route, or
  Enable Physical controls.
- Normal GUI start launches VLC2SS with the CoreAudio backend and physical
  monitor flag enabled:
  `--aout=vlc2ss`, `--vlc2ss-output=coreaudio`,
  `--vlc2ss-enable-coreaudio-output`, and
  `--vlc2ss-enable-physical-monitor-output`.
- Output 1 local monitor is the default audible path. Missing, unset, invalid,
  or unapproved Output 2 must not block local monitor playback or blank meters.
- Output 2 production output is guarded. Use CoreAudio APIs or the provided
  `vlc2ss_coreaudio_probe` helper to confirm that the device UID exists, the
  channel layout and sample rate are compatible, and the buffer format is
  supported. If the probe fails, block Sonic Sphere production output only and
  surface the exact fix to the user.
- Keep environment variables explicit. When launching VLC from the GUI, always
  set `VLC_PLUGIN_PATH` and `VLC_DATA_PATH` to the paths within the `vlc2ss`
  build output. Do not allow the plugin to be discovered implicitly from system
  or user plugin directories.
- Maintain test coverage. When altering launch arguments or adding features,
  update the unit tests in `extras/vlc2ss/vlc2ssgui/Tests` accordingly. Ensure
  the normal start path, automatic Output 2 validation, local monitor fallback,
  and meter independence are tested.
- Preserve backwards compatibility with the plugin's defaults. The plugin
  defaults the `vlc2ss-output` option to `null` when unset. Do not change this
  behavior; choose the appropriate output through CLI arguments or
  configuration.

## VLC2SSGUI Auto Output Workflow

- `VLC2SSOutputMode.safeAttach` remains as an internal compatibility enum case,
  but the GUI must not present it to the operator and it must not map to silent
  null output for the normal start path.
- Normal GUI start maps to `--aout=vlc2ss`, `--vlc2ss-output=coreaudio`,
  `--vlc2ss-enable-coreaudio-output`, and
  `--vlc2ss-enable-physical-monitor-output`.
- Use `AutoOutputCoordinator` to decide the visible state and internal next
  action. It may auto-probe Output 2, report a blocking reason, or request
  production activation, but the UI should remain a one-button operator surface.
- Use `VLC2SSPhysicalOutputProbeGate.evaluate(profile:probe:)` before allowing
  Sonic Sphere production output. A rejected gate must leave Output 1 local
  monitor and meters alive and surface the returned diagnostic as an exact fix.
- Changing the active production device or route invalidates prior probe
  approval. Probe results are facts about a specific device UID, channel range,
  sample rate, format fact set, and buffer layout; never reuse them after a
  profile change.
- Keep `VLC_PLUGIN_PATH`, `VLC_DATA_PATH`, and the helper path explicit. The
  output-state change must not alter plugin discovery.

## Contribution Workflow

- Use standard Git branching practices. Submit pull requests with descriptive
  titles and include references to relevant issues or work packages.
- Run `swift test --package-path extras/vlc2ss/vlc2ssgui` before opening a GUI
  pull request to ensure all unit tests pass.
- Run `scripts/verify-stable-vlc-baseline.sh --require-pristine-app` to confirm
  that no files have been added to the system VLC bundle.
- Include updates to this `AGENTS.md` file whenever the repository's
  operational policies change.

## Prompt Closeout

- For work-package or slice-based prompts, always finish the final response by
  stating:
  - the slice number just completed;
  - the next slice number;
  - what the next slice is for;
  - in plain language, what the user is expected to check or test, if anything.
- If no user-side check is required, say that plainly.

## Orbisonic-Family GUI Rules

- Keep the app shell fixed: top tab ribbon and left operator rail stay visible
  while only the right workspace scrolls.
- Use title-only tray headers in Settings and Diagnostics; trays should start
  collapsed unless a slice explicitly says otherwise.
- Keep operator copy minimal in control panels. Avoid subtitles, kickers,
  top-right status bubbles, and explanatory text inside the main work surface.
- Split the left rail into operational sections when useful, such as
  `VLC Status` and `Signal Path`, rather than mixing raw implementation details
  into one list.
