# VLC2SSGUI Agent Notes

## Design Language

- Use the Orbisonic-family macOS workbench shell for this app.
- Keep the window minimum at `1360 x 820`.
- Use a persistent outlined top tab ribbon for `Main`, `Settings`, and `Diagnostics`.
- Keep tab content fixed and dense; do not use a page-level `ScrollView`.
- Use `16px` gaps between peer panels.
- Do not nest framed cards/panels inside other framed cards/panels.
- Settings headers are title-only; rows should use short labels and strict left/right alignment.
- Keep the first read-only monitor honest: if the control channel does not exist, show the renderer-mode control disabled and do not fake a state transition.

## Runtime Boundary

- Do not add GUI/control work to VLC `Play()`.
- Do not use HTTP, UDP, WebSockets, or network transport for the primary local monitor path.
- Treat null/file backend GUI smokes as development proof only, not physical Sonic Sphere hardware proof.
- Expose one operator launch action: `Start VLC2SS`. Do not expose Safe Attach,
  Probe Route, or Enable Physical controls.
- Normal GUI start uses CoreAudio with the physical monitor flag enabled so
  Output 1 can be audible even when Output 2 is unset, invalid, or unapproved.
- Use `AutoOutputCoordinator` for visible status and internal action requests.
  It owns automatic Output 2 probing, blocking reasons, and Sonic Sphere
  production readiness.
- Only allow Sonic Sphere production output after
  `VLC2SSPhysicalOutputProbeGate.evaluate(profile:probe:)` approves the latest
  production route probe for the current active profile. A rejected probe must
  leave local monitor playback and meters alive.
- Keep `VLC_PLUGIN_PATH`, `VLC_DATA_PATH`, and `VLC2SS_TELEMETRY_HELPER`
  explicit. Never rely on system/user VLC plugin discovery and never copy
  VLC2SS payloads into `/Applications/VLC.app`.

## Prompt Closeout

- For work-package or slice-based prompts, always finish the final response by stating:
  - the slice number just completed;
  - the next slice number;
  - what the next slice is for;
  - in plain language, what the user is expected to check or test, if anything.
- If no user-side check is required, say that plainly.
