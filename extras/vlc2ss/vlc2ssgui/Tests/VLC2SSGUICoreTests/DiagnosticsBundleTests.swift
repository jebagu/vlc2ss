import XCTest
@testable import VLC2SSGUICore

final class DiagnosticsBundleTests: XCTestCase {
    func testDiagnosticsIncludeTelemetryRendererInventoryAndUnavailableFields() {
        let snapshot = TelemetrySnapshot(
            status: .active,
            sequence: 42,
            providerID: "provider-a",
            writerPID: 1234,
            schemaVersion: 6,
            rendererID: "equal_mono_31",
            backendName: "file",
            inputLayoutName: "Stereo",
            sampleRate: 48_000,
            inputChannelCount: 2,
            outputChannelCount: 31,
            productionRouteState: "preview-only",
            productionDeviceName: "file backend",
            productionChannelStart: 0,
            productionChannelCount: 31,
            monitorRouteState: "preview-only",
            monitorDownmixPolicy: "dolby-loro-minus3db-v1",
            renderedFrames: 4_800,
            backendDiagnosticsAvailable: true,
            backendDryRun: true,
            backendHandoffReady: true,
            backendCallbackReady: true,
            backendHandoffCapacityFrames: 256,
            backendHandoffAvailableFrames: 4,
            backendDeviceOutputChannels: 64,
            backendDeviceOutputBufferCount: 2,
            backendDeviceMaxChannelsPerBuffer: 32,
            backendConfiguredChannelStart: 0,
            backendConfiguredChannelCount: 31,
            backendDeviceNominalSampleRate: 48_000,
            backendDeviceSampleRateMatch: true,
            backendDeviceFormatFactsReady: true,
            backendSelectedDeviceUID: "coreaudio-device-a",
            backendNameSnapshot: "Sonic Sphere Bridge",
            backendActualDeviceName: "Sonic Sphere Bridge Renamed",
            backendHandoffWriteCount: 2,
            backendHandoffReadCount: 1,
            backendHandoffOverrunFrames: 3,
            backendHandoffUnderrunFrames: 5,
            backendCallbackCount: 7,
            backendAcceptedFrames: 11,
            backendRejectedFrames: 13,
            monitorBackendDiagnosticsAvailable: true,
            monitorBackendPhysicalOutputEnabled: true,
            monitorBackendPrepared: true,
            monitorBackendStreamOpen: false,
            monitorBackendPhysicalProof: false,
            monitorBackendHandoffReady: true,
            monitorBackendCallbackReady: true,
            monitorBackendHandoffCapacityFrames: 512,
            monitorBackendHandoffAvailableFrames: 8,
            monitorBackendDeviceOutputChannels: 8,
            monitorBackendDeviceOutputBufferCount: 1,
            monitorBackendDeviceMaxChannelsPerBuffer: 8,
            monitorBackendConfiguredChannelStart: 0,
            monitorBackendConfiguredChannelCount: 2,
            monitorBackendDeviceNominalSampleRate: 48_000,
            monitorBackendDeviceSampleRateMatch: true,
            monitorBackendDeviceFormatFactsReady: true,
            monitorBackendSelectedDeviceUID: "monitor-device-a",
            monitorBackendNameSnapshot: "Studio Monitor",
            monitorBackendActualDeviceName: "Studio Monitor",
            monitorBackendHandoffWriteCount: 21,
            monitorBackendHandoffReadCount: 20,
            monitorBackendHandoffOverrunFrames: 1,
            monitorBackendHandoffUnderrunFrames: 2,
            monitorBackendCallbackCount: 30,
            monitorBackendAcceptedFrames: 1024,
            monitorBackendRejectedFrames: 3,
            monitorBackendState: "failed",
            monitorBackendMessage: "monitor_coreaudio_device_not_found",
            monitorLevels: [
                TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1),
                TelemetryLevel(samplePeakLinear: 0.4, rmsLinear: 0.2)
            ]
        )
        let inventory = RendererInventoryResult(
            rendererRoot: "/tmp/renderers",
            entries: [
                RendererEntry(
                    id: "equal_mono_31",
                    displayName: "All Mono 31",
                    family: "built-in",
                    channelCount: nil,
                    outputCount: 31,
                    lfeOutputIndex: 30,
                    targetTopology: "fey-30.1",
                    path: nil,
                    isBuiltIn: true,
                    validationState: .valid
                )
            ],
            error: nil,
            loadedAt: Date(timeIntervalSince1970: 0)
        )
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: "coreaudio-device-a",
            productionCoreAudioDeviceNameSnapshot: "Sonic Sphere Bridge",
            monitorEnabled: true,
            monitorCoreAudioDeviceUID: "monitor-device-a",
            monitorCoreAudioDeviceNameSnapshot: "Studio Monitor",
            monitorDownmixPolicy: "dolby-loro-minus3db-v1"
        )

        let text = DiagnosticsBundle.make(
            snapshot: snapshot,
            inventory: inventory,
            activeProfile: profile,
            activeProfilePath: "/tmp/active-profile.json",
            appName: "VLC2SSGUI-Test",
            appVersion: "test",
            appBuild: "1",
            appBuildHash: "abc123",
            machineAddress: "test-mac.local",
            guiPID: 5678,
            sourceSummary: "Stereo source",
            audioSummary: "2 in -> 31 out @ 48000 Hz",
            logFilePath: "/tmp/VLC2SSGUI.log"
        )

        XCTAssertTrue(text.contains("app_name: VLC2SSGUI-Test"))
        XCTAssertTrue(text.contains("app_build_hash: abc123"))
        XCTAssertTrue(text.contains("machine_address: test-mac.local"))
        XCTAssertTrue(text.contains("gui_pid: 5678"))
        XCTAssertTrue(text.contains("vlc_writer_pid: 1234"))
        XCTAssertTrue(text.contains("source_identity: Stereo source"))
        XCTAssertTrue(text.contains("audio_identity: 2 in -> 31 out @ 48000 Hz"))
        XCTAssertTrue(text.contains("last_error: none"))
        XCTAssertTrue(text.contains("status: active"))
        XCTAssertTrue(text.contains("log_file: /tmp/VLC2SSGUI.log"))
        XCTAssertTrue(text.contains("active_profile_path: /tmp/active-profile.json"))
        XCTAssertTrue(text.contains("active_profile_production_device_uid: coreaudio-device-a"))
        XCTAssertTrue(text.contains("active_profile_monitor_enabled: true"))
        XCTAssertTrue(text.contains("active_profile_monitor_device_name_snapshot: Studio Monitor"))
        XCTAssertTrue(text.contains("active_profile_monitor_downmix_policy: dolby-loro-minus3db-v1"))
        XCTAssertTrue(text.contains("renderer_id: equal_mono_31"))
        XCTAssertTrue(text.contains("backend_name: file"))
        XCTAssertTrue(text.contains("production_route_state: preview-only"))
        XCTAssertTrue(text.contains("production_device_name: file backend"))
        XCTAssertTrue(text.contains("monitor_route_state: preview-only"))
        XCTAssertTrue(text.contains("monitor_downmix_policy: dolby-loro-minus3db-v1"))
        XCTAssertTrue(text.contains("monitor_meter_count: 2"))
        XCTAssertTrue(text.contains("backend_diagnostics_available: true"))
        XCTAssertTrue(text.contains("backend_selected_device_uid: coreaudio-device-a"))
        XCTAssertTrue(text.contains("backend_name_snapshot: Sonic Sphere Bridge"))
        XCTAssertTrue(text.contains("backend_actual_device_name: Sonic Sphere Bridge Renamed"))
        XCTAssertTrue(text.contains("backend_device_output_channels: 64"))
        XCTAssertTrue(text.contains("backend_configured_channel_count: 31"))
        XCTAssertTrue(text.contains("backend_device_format_facts_ready: true"))
        XCTAssertTrue(text.contains("backend_handoff_capacity_frames: 256"))
        XCTAssertTrue(text.contains("backend_handoff_overrun_frames: 3"))
        XCTAssertTrue(text.contains("backend_accepted_frames: 11"))
        XCTAssertTrue(text.contains("monitor_backend_diagnostics_available: true"))
        XCTAssertTrue(text.contains("monitor_backend_physical_output_enabled: true"))
        XCTAssertTrue(text.contains("monitor_backend_stream_open: false"))
        XCTAssertTrue(text.contains("monitor_backend_selected_device_uid: monitor-device-a"))
        XCTAssertTrue(text.contains("monitor_backend_configured_channel_count: 2"))
        XCTAssertTrue(text.contains("monitor_backend_handoff_capacity_frames: 512"))
        XCTAssertTrue(text.contains("monitor_backend_handoff_underrun_frames: 2"))
        XCTAssertTrue(text.contains("monitor_backend_accepted_frames: 1024"))
        XCTAssertTrue(text.contains("monitor_backend_state: failed"))
        XCTAssertTrue(text.contains("monitor_backend_message: monitor_coreaudio_device_not_found"))
        XCTAssertTrue(text.contains("renderer_count: 1"))
        XCTAssertTrue(text.contains("input_layout_name: Stereo"))
        XCTAssertTrue(text.contains("shared_memory_name: unavailable in schema v6 GUI bridge"))
    }
}
