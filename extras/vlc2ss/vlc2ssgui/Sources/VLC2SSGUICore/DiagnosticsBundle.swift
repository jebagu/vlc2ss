import Foundation

public struct DiagnosticsBundle {
    public static func make(
        snapshot: TelemetrySnapshot,
        inventory: RendererInventoryResult,
        activeProfile: ActiveProfile = .standard,
        activeProfilePath: String = AppPaths.activeProfileURL.path,
        appName: String = "VLC2SSGUI",
        appVersion: String = "unavailable",
        appBuild: String = "unavailable",
        appBuildHash: String = "not embedded",
        machineAddress: String = VLC2SSMachineAddress.current,
        guiPID: Int32 = ProcessInfo.processInfo.processIdentifier,
        sourceSummary: String? = nil,
        audioSummary: String? = nil,
        logFilePath: String = AppLogger.logFilePath
    ) -> String {
        let sourceIdentity = sourceSummary ?? display(snapshot.inputLayoutName)
        let audioIdentity = audioSummary ?? audioIdentity(snapshot)
        let lastError = snapshot.displayError.isEmpty ? "none" : snapshot.displayError

        var lines: [String] = []
        lines.append("VLC2SSGUI Diagnostics")
        lines.append("app_name: \(appName)")
        lines.append("app_version: \(appVersion)")
        lines.append("app_build: \(appBuild)")
        lines.append("app_build_hash: \(appBuildHash)")
        lines.append("machine_address: \(display(machineAddress))")
        lines.append("gui_pid: \(guiPID)")
        lines.append("vlc_writer_pid: \(snapshot.writerPID == 0 ? "unavailable" : String(snapshot.writerPID))")
        lines.append("source_identity: \(sourceIdentity)")
        lines.append("audio_identity: \(audioIdentity)")
        lines.append("last_error: \(lastError)")
        lines.append("log_file: \(logFilePath)")
        lines.append("registry_path: \(AppPaths.telemetryRegistryPath)")
        lines.append("renderer_root: \(inventory.rendererRoot)")
        if let error = inventory.error {
            lines.append("renderer_inventory_error: \(error)")
        }
        lines.append("")
        lines.append("Active Profile")
        lines.append("active_profile_path: \(activeProfilePath)")
        lines.append("active_profile_schema_version: \(activeProfile.schemaVersion)")
        lines.append("active_profile_renderer_id: \(activeProfile.rendererID)")
        lines.append("active_profile_renderer_mode: \(activeProfile.rendererMode)")
        lines.append("active_profile_production_device_uid: \(activeProfile.productionCoreAudioDeviceUID)")
        lines.append("active_profile_production_device_name_snapshot: \(activeProfile.productionCoreAudioDeviceNameSnapshot)")
        lines.append("active_profile_production_channel_start: \(activeProfile.productionOutputChannelStart)")
        lines.append("active_profile_production_channel_count: \(activeProfile.productionOutputChannelCount)")
        lines.append("active_profile_monitor_enabled: \(activeProfile.monitorEnabled)")
        lines.append("active_profile_monitor_device_uid: \(activeProfile.monitorCoreAudioDeviceUID)")
        lines.append("active_profile_monitor_device_name_snapshot: \(activeProfile.monitorCoreAudioDeviceNameSnapshot)")
        lines.append("active_profile_monitor_channel_start: \(activeProfile.monitorOutputChannelStart)")
        lines.append("active_profile_monitor_channel_count: \(activeProfile.monitorOutputChannelCount)")
        lines.append("active_profile_monitor_downmix_policy: \(activeProfile.monitorDownmixPolicy)")
        lines.append("")
        lines.append("Telemetry")
        lines.append("status: \(snapshot.status.rawValue)")
        lines.append("provider_id: \(snapshot.providerID.isEmpty ? "unavailable" : snapshot.providerID)")
        lines.append("writer_pid: \(snapshot.writerPID)")
        lines.append("schema_version: \(snapshot.schemaVersion)")
        lines.append("sequence: \(snapshot.sequence)")
        lines.append("heartbeat_age_ms: \(snapshot.heartbeatAgeMS.map(String.init) ?? "unavailable")")
        lines.append("last_app_read_unix_ms: \(snapshot.lastReadUnixMS)")
        lines.append("renderer_id: \(snapshot.rendererID.isEmpty ? "unavailable" : snapshot.rendererID)")
        lines.append("backend_name: \(snapshot.backendName.isEmpty ? "unavailable" : snapshot.backendName)")
        lines.append("input_layout_name: \(snapshot.inputLayoutName.isEmpty ? "unavailable" : snapshot.inputLayoutName)")
        lines.append("sample_rate: \(snapshot.sampleRate)")
        lines.append("input_channel_count: \(snapshot.inputChannelCount)")
        lines.append("output_channel_count: \(snapshot.outputChannelCount)")
        lines.append("production_route_state: \(snapshot.productionRouteState.isEmpty ? "unavailable" : snapshot.productionRouteState)")
        lines.append("production_device_name: \(snapshot.productionDeviceName.isEmpty ? "unavailable" : snapshot.productionDeviceName)")
        lines.append("production_channel_start: \(snapshot.productionChannelStart)")
        lines.append("production_channel_count: \(snapshot.productionChannelCount)")
        lines.append("monitor_route_state: \(snapshot.monitorRouteState.isEmpty ? "unavailable" : snapshot.monitorRouteState)")
        lines.append("monitor_device_name: \(snapshot.monitorDeviceName.isEmpty ? "unavailable" : snapshot.monitorDeviceName)")
        lines.append("monitor_channel_start: \(snapshot.monitorChannelStart)")
        lines.append("monitor_channel_count: \(snapshot.monitorChannelCount)")
        lines.append("monitor_downmix_policy: \(snapshot.monitorDownmixPolicy.isEmpty ? "unavailable" : snapshot.monitorDownmixPolicy)")
        lines.append("monitor_meter_count: \(snapshot.monitorLevels.count)")
        lines.append("stream_generation: \(snapshot.streamGeneration)")
        lines.append("rendered_frames: \(snapshot.renderedFrames)")
        lines.append("timing_report_count: \(snapshot.timingReportCount)")
        lines.append("underrun_count: \(snapshot.underrunCount)")
        lines.append("overrun_count: \(snapshot.overrunCount)")
        lines.append("file_ring_overrun_count: \(snapshot.fileRingOverrunCount)")
        lines.append("level_stats_drop_count: \(snapshot.levelStatsDropCount)")
        lines.append("backend_diagnostics_available: \(snapshot.backendDiagnosticsAvailable)")
        lines.append("backend_dry_run: \(snapshot.backendDryRun)")
        lines.append("backend_physical_proof: \(snapshot.backendPhysicalProof)")
        lines.append("backend_stream_open: \(snapshot.backendStreamOpen)")
        lines.append("backend_handoff_ready: \(snapshot.backendHandoffReady)")
        lines.append("backend_callback_ready: \(snapshot.backendCallbackReady)")
        lines.append("backend_handoff_capacity_frames: \(snapshot.backendHandoffCapacityFrames)")
        lines.append("backend_handoff_available_frames: \(snapshot.backendHandoffAvailableFrames)")
        lines.append("backend_selected_device_uid: \(snapshot.backendSelectedDeviceUID.isEmpty ? "unavailable" : snapshot.backendSelectedDeviceUID)")
        lines.append("backend_name_snapshot: \(snapshot.backendNameSnapshot.isEmpty ? "unavailable" : snapshot.backendNameSnapshot)")
        lines.append("backend_actual_device_name: \(snapshot.backendActualDeviceName.isEmpty ? "unavailable" : snapshot.backendActualDeviceName)")
        lines.append("backend_device_output_channels: \(snapshot.backendDeviceOutputChannels)")
        lines.append("backend_device_output_buffer_count: \(snapshot.backendDeviceOutputBufferCount)")
        lines.append("backend_device_max_channels_per_buffer: \(snapshot.backendDeviceMaxChannelsPerBuffer)")
        lines.append("backend_configured_channel_start: \(snapshot.backendConfiguredChannelStart)")
        lines.append("backend_configured_channel_count: \(snapshot.backendConfiguredChannelCount)")
        lines.append("backend_device_nominal_sample_rate: \(snapshot.backendDeviceNominalSampleRate)")
        lines.append("backend_device_sample_rate_match: \(snapshot.backendDeviceSampleRateMatch)")
        lines.append("backend_device_format_facts_ready: \(snapshot.backendDeviceFormatFactsReady)")
        lines.append("backend_handoff_write_count: \(snapshot.backendHandoffWriteCount)")
        lines.append("backend_handoff_read_count: \(snapshot.backendHandoffReadCount)")
        lines.append("backend_handoff_overrun_frames: \(snapshot.backendHandoffOverrunFrames)")
        lines.append("backend_handoff_underrun_frames: \(snapshot.backendHandoffUnderrunFrames)")
        lines.append("backend_callback_count: \(snapshot.backendCallbackCount)")
        lines.append("backend_accepted_frames: \(snapshot.backendAcceptedFrames)")
        lines.append("backend_rejected_frames: \(snapshot.backendRejectedFrames)")
        lines.append("monitor_backend_diagnostics_available: \(snapshot.monitorBackendDiagnosticsAvailable)")
        lines.append("monitor_backend_physical_output_enabled: \(snapshot.monitorBackendPhysicalOutputEnabled)")
        lines.append("monitor_backend_prepared: \(snapshot.monitorBackendPrepared)")
        lines.append("monitor_backend_stream_open: \(snapshot.monitorBackendStreamOpen)")
        lines.append("monitor_backend_physical_proof: \(snapshot.monitorBackendPhysicalProof)")
        lines.append("monitor_backend_handoff_ready: \(snapshot.monitorBackendHandoffReady)")
        lines.append("monitor_backend_callback_ready: \(snapshot.monitorBackendCallbackReady)")
        lines.append("monitor_backend_handoff_capacity_frames: \(snapshot.monitorBackendHandoffCapacityFrames)")
        lines.append("monitor_backend_handoff_available_frames: \(snapshot.monitorBackendHandoffAvailableFrames)")
        lines.append("monitor_backend_selected_device_uid: \(snapshot.monitorBackendSelectedDeviceUID.isEmpty ? "unavailable" : snapshot.monitorBackendSelectedDeviceUID)")
        lines.append("monitor_backend_name_snapshot: \(snapshot.monitorBackendNameSnapshot.isEmpty ? "unavailable" : snapshot.monitorBackendNameSnapshot)")
        lines.append("monitor_backend_actual_device_name: \(snapshot.monitorBackendActualDeviceName.isEmpty ? "unavailable" : snapshot.monitorBackendActualDeviceName)")
        lines.append("monitor_backend_device_output_channels: \(snapshot.monitorBackendDeviceOutputChannels)")
        lines.append("monitor_backend_device_output_buffer_count: \(snapshot.monitorBackendDeviceOutputBufferCount)")
        lines.append("monitor_backend_device_max_channels_per_buffer: \(snapshot.monitorBackendDeviceMaxChannelsPerBuffer)")
        lines.append("monitor_backend_configured_channel_start: \(snapshot.monitorBackendConfiguredChannelStart)")
        lines.append("monitor_backend_configured_channel_count: \(snapshot.monitorBackendConfiguredChannelCount)")
        lines.append("monitor_backend_device_nominal_sample_rate: \(snapshot.monitorBackendDeviceNominalSampleRate)")
        lines.append("monitor_backend_device_sample_rate_match: \(snapshot.monitorBackendDeviceSampleRateMatch)")
        lines.append("monitor_backend_device_format_facts_ready: \(snapshot.monitorBackendDeviceFormatFactsReady)")
        lines.append("monitor_backend_handoff_write_count: \(snapshot.monitorBackendHandoffWriteCount)")
        lines.append("monitor_backend_handoff_read_count: \(snapshot.monitorBackendHandoffReadCount)")
        lines.append("monitor_backend_handoff_overrun_frames: \(snapshot.monitorBackendHandoffOverrunFrames)")
        lines.append("monitor_backend_handoff_underrun_frames: \(snapshot.monitorBackendHandoffUnderrunFrames)")
        lines.append("monitor_backend_callback_count: \(snapshot.monitorBackendCallbackCount)")
        lines.append("monitor_backend_accepted_frames: \(snapshot.monitorBackendAcceptedFrames)")
        lines.append("monitor_backend_rejected_frames: \(snapshot.monitorBackendRejectedFrames)")
        lines.append("monitor_backend_state: \(snapshot.monitorBackendState.isEmpty ? "unavailable" : snapshot.monitorBackendState)")
        lines.append("monitor_backend_message: \(snapshot.monitorBackendMessage.isEmpty ? "unavailable" : snapshot.monitorBackendMessage)")
        lines.append("error_message: \(lastError)")
        lines.append("")
        lines.append("Renderer Inventory")
        lines.append("renderer_count: \(inventory.entries.count)")
        for entry in inventory.entries {
            lines.append("renderer: \(entry.id) | name=\(entry.displayName) | family=\(entry.family) | channels=\(entry.channelCount.map(String.init) ?? "unavailable") | outputs=\(entry.outputCount.map(String.init) ?? "unavailable") | lfe_index=\(entry.lfeOutputIndex.map(String.init) ?? "unavailable") | validation=\(entry.validationState.displayName) | path=\(entry.path ?? "built-in")")
        }
        lines.append("")
        lines.append("Unavailable Telemetry Fields")
        lines.append("renderer_source: unavailable in schema v6")
        lines.append("target_topology_id: unavailable in schema v6")
        lines.append("backend_state_enum: unavailable in schema v6")
        lines.append("pause_count: unavailable in schema v6")
        lines.append("flush_count: unavailable in schema v6")
        lines.append("drain_count: unavailable in schema v6")
        lines.append("shared_memory_name: unavailable in schema v6 GUI bridge")
        return lines.joined(separator: "\n")
    }

    private static func audioIdentity(_ snapshot: TelemetrySnapshot) -> String {
        let sampleRate = snapshot.sampleRate == 0 ? "unavailable Hz" : "\(snapshot.sampleRate) Hz"
        return "\(snapshot.inputChannelCount) in -> \(snapshot.outputChannelCount) out @ \(sampleRate)"
    }

    private static func display(_ value: String) -> String {
        let trimmed = value.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? "unavailable" : trimmed
    }
}
