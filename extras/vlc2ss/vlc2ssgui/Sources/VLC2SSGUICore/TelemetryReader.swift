import Foundation
import VLC2SSTelemetryBridge

struct TelemetryReadFrame {
    let status: ProviderState
    let providerID: String
    let readError: String

    private let raw: vlc2ss_bridge_read_result_t

    init(raw: vlc2ss_bridge_read_result_t) {
        self.raw = raw
        status = ProviderState(rawStatus: Int32(raw.status))
        providerID = Self.fixedCString(raw.provider_id)
        readError = Self.fixedCString(raw.read_error)
    }

    func makeSnapshot() -> TelemetrySnapshot {
        TelemetrySnapshot(
            status: status,
            sequence: raw.sequence,
            providerID: providerID,
            writerPID: raw.writer_pid,
            schemaVersion: raw.schema_version,
            rendererID: Self.fixedCString(raw.renderer_id),
            backendName: Self.fixedCString(raw.backend_name),
            inputLayoutName: Self.fixedCString(raw.input_layout_name),
            sampleRate: raw.sample_rate,
            inputChannelCount: raw.input_channel_count,
            outputChannelCount: raw.output_channel_count,
            productionRouteState: Self.fixedCString(raw.production_route_state),
            productionDeviceName: Self.fixedCString(raw.production_device_name),
            productionChannelStart: raw.production_channel_start,
            productionChannelCount: raw.production_channel_count,
            monitorRouteState: Self.fixedCString(raw.monitor_route_state),
            monitorDeviceName: Self.fixedCString(raw.monitor_device_name),
            monitorChannelStart: raw.monitor_channel_start,
            monitorChannelCount: raw.monitor_channel_count,
            monitorDownmixPolicy: Self.fixedCString(raw.monitor_downmix_policy),
            streamGeneration: raw.stream_generation,
            renderedFrames: raw.rendered_frames,
            timingReportCount: raw.timing_report_count,
            underrunCount: raw.underrun_count,
            overrunCount: raw.overrun_count,
            fileRingOverrunCount: raw.file_ring_overrun_count,
            levelStatsDropCount: raw.level_stats_drop_count,
            backendDiagnosticsAvailable: raw.backend_diagnostics_available != 0,
            backendDryRun: raw.backend_dry_run != 0,
            backendPhysicalProof: raw.backend_physical_proof != 0,
            backendStreamOpen: raw.backend_stream_open != 0,
            backendHandoffReady: raw.backend_handoff_ready != 0,
            backendCallbackReady: raw.backend_callback_ready != 0,
            backendHandoffCapacityFrames: raw.backend_handoff_capacity_frames,
            backendHandoffAvailableFrames: raw.backend_handoff_available_frames,
            backendDeviceOutputChannels: raw.backend_device_output_channels,
            backendDeviceOutputBufferCount: raw.backend_device_output_buffer_count,
            backendDeviceMaxChannelsPerBuffer: raw.backend_device_max_channels_per_buffer,
            backendConfiguredChannelStart: raw.backend_configured_channel_start,
            backendConfiguredChannelCount: raw.backend_configured_channel_count,
            backendDeviceNominalSampleRate: raw.backend_device_nominal_sample_rate,
            backendDeviceSampleRateMatch: raw.backend_device_sample_rate_match != 0,
            backendDeviceFormatFactsReady: raw.backend_device_format_facts_ready != 0,
            backendSelectedDeviceUID: Self.fixedCString(raw.backend_selected_device_uid),
            backendNameSnapshot: Self.fixedCString(raw.backend_name_snapshot),
            backendActualDeviceName: Self.fixedCString(raw.backend_actual_device_name),
            backendHandoffWriteCount: raw.backend_handoff_write_count,
            backendHandoffReadCount: raw.backend_handoff_read_count,
            backendHandoffOverrunFrames: raw.backend_handoff_overrun_frames,
            backendHandoffUnderrunFrames: raw.backend_handoff_underrun_frames,
            backendCallbackCount: raw.backend_callback_count,
            backendAcceptedFrames: raw.backend_accepted_frames,
            backendRejectedFrames: raw.backend_rejected_frames,
            monitorBackendDiagnosticsAvailable: raw.monitor_backend_diagnostics_available != 0,
            monitorBackendPhysicalOutputEnabled: raw.monitor_backend_physical_output_enabled != 0,
            monitorBackendPrepared: raw.monitor_backend_prepared != 0,
            monitorBackendStreamOpen: raw.monitor_backend_stream_open != 0,
            monitorBackendPhysicalProof: raw.monitor_backend_physical_proof != 0,
            monitorBackendHandoffReady: raw.monitor_backend_handoff_ready != 0,
            monitorBackendCallbackReady: raw.monitor_backend_callback_ready != 0,
            monitorBackendHandoffCapacityFrames: raw.monitor_backend_handoff_capacity_frames,
            monitorBackendHandoffAvailableFrames: raw.monitor_backend_handoff_available_frames,
            monitorBackendDeviceOutputChannels: raw.monitor_backend_device_output_channels,
            monitorBackendDeviceOutputBufferCount: raw.monitor_backend_device_output_buffer_count,
            monitorBackendDeviceMaxChannelsPerBuffer: raw.monitor_backend_device_max_channels_per_buffer,
            monitorBackendConfiguredChannelStart: raw.monitor_backend_configured_channel_start,
            monitorBackendConfiguredChannelCount: raw.monitor_backend_configured_channel_count,
            monitorBackendDeviceNominalSampleRate: raw.monitor_backend_device_nominal_sample_rate,
            monitorBackendDeviceSampleRateMatch: raw.monitor_backend_device_sample_rate_match != 0,
            monitorBackendDeviceFormatFactsReady: raw.monitor_backend_device_format_facts_ready != 0,
            monitorBackendSelectedDeviceUID: Self.fixedCString(raw.monitor_backend_selected_device_uid),
            monitorBackendNameSnapshot: Self.fixedCString(raw.monitor_backend_name_snapshot),
            monitorBackendActualDeviceName: Self.fixedCString(raw.monitor_backend_actual_device_name),
            monitorBackendHandoffWriteCount: raw.monitor_backend_handoff_write_count,
            monitorBackendHandoffReadCount: raw.monitor_backend_handoff_read_count,
            monitorBackendHandoffOverrunFrames: raw.monitor_backend_handoff_overrun_frames,
            monitorBackendHandoffUnderrunFrames: raw.monitor_backend_handoff_underrun_frames,
            monitorBackendCallbackCount: raw.monitor_backend_callback_count,
            monitorBackendAcceptedFrames: raw.monitor_backend_accepted_frames,
            monitorBackendRejectedFrames: raw.monitor_backend_rejected_frames,
            monitorBackendState: Self.fixedCString(raw.monitor_backend_state),
            monitorBackendMessage: Self.fixedCString(raw.monitor_backend_message),
            errorMessage: Self.fixedCString(raw.error_message),
            readError: readError,
            inputLevels: Self.fixedLevels(raw.input_levels, count: min(Int(raw.input_channel_count), 32)),
            outputLevels: Self.fixedLevels(raw.output_levels, count: min(Int(raw.output_channel_count), 31)),
            monitorLevels: Self.fixedLevels(raw.monitor_levels, count: min(Int(raw.monitor_channel_count), 2)),
            heartbeatUnixMS: raw.heartbeat_unix_ms,
            lastReadUnixMS: raw.last_read_unix_ms
        )
    }

    private static func fixedCString<T>(_ value: T) -> String {
        var value = value
        return withUnsafeBytes(of: &value) { rawBuffer in
            let end = rawBuffer.firstIndex(of: 0) ?? rawBuffer.endIndex
            return String(decoding: rawBuffer[..<end], as: UTF8.self)
        }
    }

    private static func fixedLevels<T>(_ value: T, count: Int) -> [TelemetryLevel] {
        var value = value
        return withUnsafeBytes(of: &value) { rawBuffer in
            let levels = rawBuffer.bindMemory(to: vlc2ss_bridge_level_t.self)
            let safeCount = min(count, levels.count)
            return (0..<safeCount).map { index in
                let level = levels[index]
                return TelemetryLevel(
                    samplePeakLinear: Double(level.sample_peak_linear),
                    rmsLinear: Double(level.rms_linear),
                    sampleCount: level.sample_count,
                    finiteCount: level.finite_count,
                    clipCount: level.clip_count,
                    nonfiniteCount: level.nonfinite_count
                )
            }
        }
    }
}

public struct TelemetryReader {
    public let provider: String?
    public let staleAfterMS: UInt64
    public let fallbackToAutoRegistryOnFailure: Bool

    public init(
        provider: String? = nil,
        staleAfterMS: UInt64 = 2_000,
        fallbackToAutoRegistryOnFailure: Bool = false
    ) {
        self.provider = provider
        self.staleAfterMS = staleAfterMS
        self.fallbackToAutoRegistryOnFailure = fallbackToAutoRegistryOnFailure
    }

    public func read() -> TelemetrySnapshot {
        readFrame().makeSnapshot()
    }

    func readFrame() -> TelemetryReadFrame {
        var raw = vlc2ss_bridge_read_result_t()
        if let provider, !provider.isEmpty {
            provider.withCString { providerCString in
                let directResult = vlc2ss_bridge_read_provider_direct(providerCString, staleAfterMS, &raw)
                if directResult != 0 && raw.status == VLC2SS_BRIDGE_STATUS_NO_PROVIDER {
                    _ = vlc2ss_bridge_read_once(providerCString, staleAfterMS, &raw)
                }
            }
            if fallbackToAutoRegistryOnFailure, raw.status != VLC2SS_BRIDGE_STATUS_ACTIVE {
                var fallbackRaw = vlc2ss_bridge_read_result_t()
                _ = vlc2ss_bridge_read_once(nil, staleAfterMS, &fallbackRaw)
                if fallbackRaw.status == VLC2SS_BRIDGE_STATUS_ACTIVE {
                    raw = fallbackRaw
                }
            }
        } else {
            _ = vlc2ss_bridge_read_once(nil, staleAfterMS, &raw)
        }

        return TelemetryReadFrame(raw: raw)
    }
}
