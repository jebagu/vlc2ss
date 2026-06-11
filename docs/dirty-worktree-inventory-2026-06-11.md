# VLC2SS Dirty Worktree Inventory - 2026-06-11

Purpose: Slice 0 safety checkpoint before validating or staging the current
VLC2SS worktree.

## Repository State

- Branch: `master`
- Upstream relation: ahead of `jebagu/master` by 5 commits at inventory time.
- Staged files: none.
- Tracked dirty files at inventory time: 48.
- Context zip decision: `VLC2SS-ChatGPT-project-context-2026-06-09.zip` was
  explicitly approved for deletion by the user and moved to Trash. It should
  not be staged or restored unless the user asks for it.

## Dirty Path Groups

### Local Hosting And Flowchart

- `AGENTS.md`
- `web/VLC2SSFlowchart/index.html`
- `web/VLC2SSFlowchart/styles.css`
- `web/VLC2SSFlowchart/app.js`

Intent: pin `VLC2SSFlowchart` to
`http://127.0.0.1:18075/VLC2SSFlowchart/` and add the local static flowchart
site.

### GUI Icon Assets

- `extras/vlc2ss/vlc2ssgui/Assets/VLC2SSLogo/VLC2SS.appiconset/*.png`
- `extras/vlc2ss/vlc2ssgui/Assets/VLC2SSLogo/VLC2SS.iconset/*.png`
- `extras/vlc2ss/vlc2ssgui/Assets/VLC2SSLogo/VLC2SS.icns`
- `extras/vlc2ss/vlc2ssgui/Assets/VLC2SSLogo/VLC2SSAppIcon.png`

Intent: regenerated VLC2SS GUI icon assets. Keep as a separate commit group
unless validation shows they belong with a packaging/app bundle slice.

### Swift Telemetry And Meter Model

- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetryReader.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/TelemetrySnapshot.swift`
- `extras/vlc2ss/vlc2ssgui/Sources/VLC2SSGUICore/VUMeterDataModel.swift`
- `extras/vlc2ss/vlc2ssgui/Tests/VLC2SSGUICoreTests/TelemetrySnapshotTests.swift`
- `extras/vlc2ss/vlc2ssgui/Tests/VLC2SSGUICoreTests/VUMeterDataModelTests.swift`

Intent: consume sanitized peak/RMS/clip telemetry and avoid fake or stale meter
activity in the GUI model.

### Meter Source And Realtime Meter Handoff

- `modules/audio_output/meson.build`
- `modules/audio_output/vlc2ss.c`
- `modules/audio_output/vlc2ss/vlc2ss_meter_source.c`
- `modules/audio_output/vlc2ss/vlc2ss_meter_source.h`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.c`
- `modules/audio_output/vlc2ss/vlc2ss_telemetry_publisher.h`
- `modules/audio_output/vlc2ss/vlc2ss_timing.c`
- `modules/audio_output/vlc2ss/vlc2ss_vlc_compat.h`

Intent: add a fixed-capacity meter source, push input/monitor/output levels from
`Play()`, and let the non-realtime telemetry publisher own peak/clip handoff.

### CoreAudio, Route Contract, And Control Staging

- `modules/audio_output/vlc2ss/vlc2ss_active_profile.c`
- `modules/audio_output/vlc2ss/vlc2ss_backend.h`
- `modules/audio_output/vlc2ss/vlc2ss_backend_coreaudio.c`
- `modules/audio_output/vlc2ss/vlc2ss_backend_file.c`
- `modules/audio_output/vlc2ss/vlc2ss_config.c`
- `modules/audio_output/vlc2ss/vlc2ss_control_server.c`

Intent: maintain fail-closed CoreAudio route facts, config/control fields, and
active profile behavior. This group must not be treated as physical output proof.

### Plugin Tests

- `test/modules/audio_output/vlc2ss.c`
- `test/modules/meson.build`

Intent: cover meter source behavior, publisher meter-source integration,
monitor downmix, and VLC2SS plugin regression paths.

### Docs, PRDs, And Work Packages

- `modules/audio_output/vlc2ss/README.md`
- `modules/audio_output/vlc2ss/VLC_GUI_SMOKE_TEST.md`
- `vlc2ss_coreaudio_production_deployment_codex_work_package.md`
- `vlc2ss_prd_update_codex_work_package.md`
- `vlc2ss_realtime_audio_compliance_audit_plan.md`
- `vlc2ss_vlc_system_prd.md`
- `vlc2ss_work_survey_2026-06-09.md`
- `vlc2ss_stabilization_bugfix_monitor_audio_codex_work_package.md`
- `docs/dirty-worktree-inventory-2026-06-11.md`

Intent: keep docs aligned with the validated implementation and provide the
next stabilization package entrypoint.

## Explicit Exclusions

- `VLC2SS-ChatGPT-project-context-2026-06-09.zip`: deleted by user approval,
  not part of the repository commit plan.

## Next Slice

Run validation before staging. The `build-v2` command below is deprecated VLC 4
harness-only coverage and must not be treated as stable VLC 3.0.23 acceptance:

```sh
meson compile -C build-v2 vlc2ss_plugin vlc2ss-telemetry-dump vlc2ss-headless-play
meson test -C build-tests-v2 test_modules_audio_output_vlc2ss --print-errorlogs
extras/vlc2ss/vlc2ssgui/Scripts/run-smoke-checklist.sh
git diff --check
```

After validation, split commits by the groups above. Do not stage broad
catch-all commits.
