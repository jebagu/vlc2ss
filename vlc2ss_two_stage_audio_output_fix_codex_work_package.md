# Codex Work Package: VLC2SS Two-Stage Audio Output Fix

Date: 2026-06-11
Owner: Codex
Status: slices 1-6 implemented; physical output proof remains operator-gated
Repo: `/Users/jeremyguillory/Documents/vibecode-projects/vlc2ss`

## 0. Overview

The current VLC2SS GUI always launches VLC with the `vlc2ss` audio-output
plugin enabled and immediately selects the CoreAudio backend. When the selected
CoreAudio device is not available or does not meet the channel/sample-rate
requirements, the plugin logs HAL errors and VLC exits without producing a crash
report.

Both the GUI and its tests assume the default launch arguments are:

```text
--aout=vlc2ss
--vlc2ss-output=null
```

This behavior can be seen in `VLC2SSVLCLaunchTarget.launchArguments`, which
currently returns only these two arguments, and in the tests that assert the same
constant. Inside the plugin, `vlc2ss-output` defaults to `null` if unspecified,
and the backend dispatcher selects the CoreAudio backend when the output name is
`default` or `coreaudio`.

To support simultaneous rendering for Sonic Sphere rendering and physical
monitoring, the plugin needs to open both the custom renderer and the CoreAudio
output. However, the GUI should not enable physical output until the selected
device is proven healthy. The goal of this work package is to implement a
two-stage startup that attaches the plugin safely and only enables physical
output after a successful probe.

## 1. Objectives

- Introduce an output-mode API that distinguishes between a safe attachment with
  no physical output and the real CoreAudio output.
- Modify launch logic to compute VLC command-line arguments based on the chosen
  mode, rather than hard-coding `--vlc2ss-output=null`.
- Implement device probing before enabling physical output, using CoreAudio APIs
  or the provided `vlc2ss_coreaudio_probe` helper to verify device existence,
  channel capacity, sample rate, and buffer compatibility.
- Expose a GUI control or automated pathway that enables physical output only
  after a successful probe and presents diagnostics if the probe fails.
- Update unit tests to cover the new output modes and to ensure unsafe device
  configurations are handled gracefully.
- Update project documentation, including `AGENTS.md`, to describe the new
  behavior and guide AI coding agents when working on VLC2SS.

## 2. Tasks

### Task 1: Add an output-mode enum

Define a new `VLC2SSOutputMode`, either as a Swift enum or similar, with cases
such as:

```swift
safeAttach
physicalCoreAudio
```

Provide a method:

```swift
launchArguments(for mode: VLC2SSOutputMode) -> [String]
```

Expected argument lists:

```text
safeAttach:
--aout=vlc2ss
--vlc2ss-output=null

physicalCoreAudio:
--aout=vlc2ss
--vlc2ss-output=coreaudio
--vlc2ss-enable-coreaudio-output
--vlc2ss-enable-physical-monitor-output
```

The default mode used by the GUI must be `safeAttach`.

### Task 2: Refactor `VLC2SSVLCLaunchTarget` and launcher

- Add a property to `VLC2SSVLCLaunchTarget` or the launcher to hold the selected
  `VLC2SSOutputMode`.
- Change `launchArguments` to call the new `launchArguments(for:)` function
  rather than returning a constant array.
- Update the launcher to accept the output mode as an input and pass the
  appropriate arguments to the `Process` instance.
- Modify tests that currently assert the old constant so they instead verify
  that `safeAttach` produces the safe arguments and `physicalCoreAudio` produces
  the full set.

### Task 3: Implement route probing

Add a function or series of functions in the GUI layer that probes the selected
CoreAudio device before enabling physical output.

Use CoreAudio APIs, such as `AudioObjectGetPropertyData`, or the existing
`vlc2ss_coreaudio_probe` tool to verify:

- The device UID exists.
- The device's channel count meets the expected 30+1 or 30+2 channel layout.
- The sample rate is supported, such as 48 kHz.
- The buffer format is compatible with the plugin.

If the probe fails, display a clear error message in the GUI and remain in
safe-attach mode.

On success, switch the mode to `physicalCoreAudio` and relaunch VLC, or toggle
output through a control channel if supported.

### Task 4: Update the GUI

- Provide a user interface element, such as a button or toggle, to attempt to
  enable physical output.
- Disable it until probe logic has verified a working device.
- Display diagnostics or failure reasons if the probe fails.
- Maintain the ability to select and probe different devices from the
  preferences view.

### Task 5: Update tests

- Modify `VLC2SSVLCLauncherTests` to use `VLC2SSOutputMode` instead of
  hard-coded argument arrays.
- Add test cases to ensure invalid device configurations result in probe
  failures and the launcher remains in `safeAttach` mode.
- Ensure `VLC_PLUGIN_PATH` and `VLC_DATA_PATH` are still passed correctly in both
  modes.

### Task 6: Documentation updates

- Revise `AGENTS.md` to describe the new two-stage startup process and to
  instruct AI coding agents not to modify `/Applications/VLC.app` or embed the
  plugin inside it.
- Document the meaning of the `VLC2SSOutputMode` values and how the GUI
  transitions between them.
- Provide manual validation steps for developers:
  - Run `swift test --package-path extras/vlc2ss/vlc2ssgui` to ensure the
    updated tests pass.
  - Run `scripts/verify-stable-vlc-baseline.sh --require-pristine-app` to
    confirm that no files were written into `VLC.app`.
  - Launch VLC via the GUI in safe-attach mode, then attempt to enable physical
    output; verify that VLC stays alive when the device is healthy and shows an
    error when it is not.
  - Use `log show` and `ps` commands to inspect the process state if VLC
    vanishes unexpectedly.

## 3. Deliverables

- Updated code implementing the `VLC2SSOutputMode` enum, the refactored launch
  logic, and the device-probe and UI gating.
- Updated unit tests reflecting the new behavior and ensuring both modes are
  covered.
- Updated `AGENTS.md` file in the repository root describing the new workflow
  and constraints for coding agents.
- Release notes summarizing the fix and instructing users to upgrade the GUI to
  avoid premature CoreAudio crashes.

## 4. Acceptance Criteria

- Launching VLC in safe-attach mode no longer attempts to open CoreAudio; VLC
  remains running even on machines with misconfigured or missing CoreAudio
  devices.
- After a successful probe, enabling physical output results in sound on the
  selected CoreAudio device, and VLC remains stable.
- When the probe fails, the GUI surfaces a clear diagnostic and does not attempt
  to enable physical output.
- `swift test` passes without test failures.
- `scripts/verify-stable-vlc-baseline.sh` confirms the app bundle is untouched.
- The updated `AGENTS.md` accurately reflects the new design and provides
  guidance to AI coding agents.

## 5. Notes

- The plugin's default output name is `null` if `vlc2ss-output` is not
  specified. This behavior should remain unchanged; the new code chooses between
  `null` and `coreaudio` based on the selected mode.
- The backend dispatcher currently maps the backend name `default` or
  `coreaudio` to the CoreAudio writer. Avoid changing this mapping; instead,
  select the correct backend name through the new mode.
- Do not place `libvlc2ss_plugin.dylib` or any other plugin files inside
  `/Applications/VLC.app/Contents/MacOS/plugins`. Always load the plugin through
  `VLC_PLUGIN_PATH` and `VLC_DATA_PATH` environment variables.
