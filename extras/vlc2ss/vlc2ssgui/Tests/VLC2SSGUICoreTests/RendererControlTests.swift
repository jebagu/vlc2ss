import XCTest
@testable import VLC2SSGUICore

final class RendererControlTests: XCTestCase {
    func testControlReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok active_renderer=stereo_2_0 requested_renderer=auto restart_required=0 restart_requested=0\n"
        )

        XCTAssertTrue(state.isAvailable)
        XCTAssertEqual(state.activeRendererID, "stereo_2_0")
        XCTAssertEqual(state.requestedMode, .automatic)
        XCTAssertFalse(state.restartRequired)
        XCTAssertFalse(state.restartRequested)
    }

    func testControlReplyParsingForAllMonoRestart() throws {
        let state = try RendererControlClient.parseReply(
            "ok active_renderer=stereo_2_0 requested_renderer=equal_mono_31 restart_required=1 restart_requested=1\n"
        )

        XCTAssertEqual(state.requestedMode, .allMono)
        XCTAssertTrue(state.restartRequired)
        XCTAssertTrue(state.restartRequested)
    }

    func testControlReplyParsingIgnoresActiveProfileReloadToken() throws {
        let state = try RendererControlClient.parseReply(
            "ok active_profile_reloaded=1 active_renderer=equal_mono_31 requested_renderer=auto restart_required=1 restart_requested=0\n"
        )

        XCTAssertEqual(state.activeRendererID, "equal_mono_31")
        XCTAssertEqual(state.requestedMode, .automatic)
        XCTAssertTrue(state.restartRequired)
        XCTAssertFalse(state.restartRequested)
    }

    func testRouteTestReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok route_test=1 route_test_target=production_31 route_test_route=production route_test_state=validation_only physical_proof=0 route_test_expected_route=production_single_output route_test_channel_index=30 route_test_start=30 route_test_count=1 route_test_start_time_unix_ms=0 route_test_stop_time_unix_ms=0 route_test_result=not_run route_test_low_level=1 route_test_operator_gate_required=1 route_test_operator_approved=0 message=preview_backend_no_physical_proof active_renderer=equal_mono_31 requested_renderer=auto restart_required=0 restart_requested=0\n"
        )

        let result = try XCTUnwrap(state.routeTestResult)
        XCTAssertEqual(result.target, "production_31")
        XCTAssertEqual(result.route, "production")
        XCTAssertEqual(result.expectedRoute, "production single output")
        XCTAssertEqual(result.displayState, "validation only")
        XCTAssertEqual(result.result, "not_run")
        XCTAssertFalse(result.physicalProof)
        XCTAssertEqual(result.channelIndex, 30)
        XCTAssertEqual(result.channelRangeDescription, "ch 31")
        XCTAssertEqual(result.startTimeUnixMS, 0)
        XCTAssertEqual(result.stopTimeUnixMS, 0)
        XCTAssertTrue(result.lowLevel)
        XCTAssertTrue(result.operatorGateRequired)
        XCTAssertFalse(result.operatorApproved)
        XCTAssertEqual(result.message, "preview_backend_no_physical_proof")
    }

    func testMonitorRouteTestUsesExplicitApprovalCommand() {
        XCTAssertEqual(RendererRouteTestTarget.monitorLR.commandValue, "monitor_lr approve=1")
    }

    func testMonitorRouteTestPlayedReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok route_test=1 route_test_target=monitor_lr route_test_route=monitor route_test_state=played physical_proof=1 route_test_expected_route=monitor_left_right route_test_channel_index=4 route_test_start=4 route_test_count=2 route_test_start_time_unix_ms=1810000000000 route_test_stop_time_unix_ms=1810000000475 route_test_result=played route_test_low_level=1 route_test_operator_gate_required=1 route_test_operator_approved=1 message=monitor_route_test_played active_renderer=equal_mono_31 requested_renderer=auto restart_required=0 restart_requested=0\n"
        )

        let result = try XCTUnwrap(state.routeTestResult)
        XCTAssertEqual(result.target, "monitor_lr")
        XCTAssertEqual(result.route, "monitor")
        XCTAssertEqual(result.expectedRoute, "monitor left right")
        XCTAssertEqual(result.displayState, "played")
        XCTAssertEqual(result.result, "played")
        XCTAssertTrue(result.physicalProof)
        XCTAssertEqual(result.channelIndex, 4)
        XCTAssertEqual(result.channelRangeDescription, "ch 5-6")
        XCTAssertEqual(result.startTimeUnixMS, 1_810_000_000_000)
        XCTAssertEqual(result.stopTimeUnixMS, 1_810_000_000_475)
        XCTAssertTrue(result.lowLevel)
        XCTAssertTrue(result.operatorGateRequired)
        XCTAssertTrue(result.operatorApproved)
        XCTAssertEqual(result.message, "monitor_route_test_played")
    }

    func testProductionProbeReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok coreaudio_probe=1 probe_state=not_ready probe_ready=0 physical_proof=0 probe_device_uid=system-default probe_device_name=System_Default probe_output_channels=2 probe_output_buffers=1 probe_max_channels_per_buffer=2 probe_nominal_sample_rate=48000.00 probe_sample_rate_match=1 probe_format_facts_ready=1 probe_start=0 probe_count=31 message=insufficient_output_channels active_renderer=equal_mono_31 requested_renderer=auto restart_required=0 restart_requested=0\n"
        )

        let result = try XCTUnwrap(state.productionProbeResult)
        XCTAssertEqual(result.displayState, "not ready")
        XCTAssertFalse(result.ready)
        XCTAssertFalse(result.physicalProof)
        XCTAssertEqual(result.deviceUID, "system-default")
        XCTAssertEqual(result.deviceName, "System Default")
        XCTAssertEqual(result.outputChannels, 2)
        XCTAssertEqual(result.outputBufferCount, 1)
        XCTAssertEqual(result.maxChannelsPerBuffer, 2)
        XCTAssertEqual(result.sampleRateDescription, "48000 Hz")
        XCTAssertTrue(result.sampleRateMatch)
        XCTAssertEqual(result.streamBufferDescription, "1 buffers / max 2 ch")
        XCTAssertEqual(result.formatFactsDescription, "ready")
        XCTAssertEqual(result.channelRangeDescription, "ch 1-31")
        XCTAssertEqual(result.message, "insufficient_output_channels")
    }

    func testProductionActivationReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok coreaudio_probe=1 probe_route=production probe_state=ready probe_ready=1 physical_proof=0 probe_device_uid=coreaudio-prod-a probe_device_name=Production_Device probe_output_channels=32 probe_output_buffers=1 probe_max_channels_per_buffer=32 probe_nominal_sample_rate=48000.00 probe_sample_rate_match=1 probe_format_facts_ready=1 probe_start=0 probe_count=31 message=coreaudio_capability_ok active_renderer=equal_mono_31 requested_renderer=auto restart_required=0 restart_requested=1\n"
        )

        let result = try XCTUnwrap(state.productionProbeResult)
        XCTAssertTrue(result.ready)
        XCTAssertEqual(result.deviceUID, "coreaudio-prod-a")
        XCTAssertEqual(result.channelRangeDescription, "ch 1-31")
        XCTAssertTrue(state.restartRequested)
    }

    func testMonitorProbeReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok coreaudio_probe=1 probe_route=monitor probe_state=ready probe_ready=1 physical_proof=0 probe_device_uid=monitor-preview probe_device_name=Monitor_Preview probe_output_channels=2 probe_output_buffers=1 probe_max_channels_per_buffer=2 probe_nominal_sample_rate=48000.00 probe_sample_rate_match=1 probe_format_facts_ready=1 probe_start=0 probe_count=2 message=coreaudio_capability_ok active_renderer=equal_mono_31 requested_renderer=auto restart_required=0 restart_requested=0\n"
        )

        XCTAssertNil(state.productionProbeResult)
        let result = try XCTUnwrap(state.monitorProbeResult)
        XCTAssertEqual(result.displayState, "ready")
        XCTAssertTrue(result.ready)
        XCTAssertFalse(result.physicalProof)
        XCTAssertEqual(result.deviceUID, "monitor-preview")
        XCTAssertEqual(result.deviceName, "Monitor Preview")
        XCTAssertEqual(result.outputChannels, 2)
        XCTAssertEqual(result.outputBufferCount, 1)
        XCTAssertEqual(result.maxChannelsPerBuffer, 2)
        XCTAssertTrue(result.sampleRateMatch)
        XCTAssertEqual(result.formatFactsDescription, "ready")
        XCTAssertEqual(result.channelRangeDescription, "ch 1-2")
        XCTAssertEqual(result.message, "coreaudio_capability_ok")
    }

    func testBackendDiagnosticsReplyParsing() throws {
        let state = try RendererControlClient.parseReply(
            "ok backend_diagnostics=1 backend_diagnostics_available=1 backend_dry_run=1 physical_proof=0 backend_stream_open=0 backend_handoff_ready=1 backend_callback_ready=1 backend_handoff_capacity_frames=256 backend_handoff_available_frames=4 backend_device_output_channels=64 backend_device_output_buffer_count=2 backend_device_max_channels_per_buffer=32 backend_configured_channel_start=0 backend_configured_channel_count=31 backend_device_nominal_sample_rate=48000.00 backend_device_sample_rate_match=1 backend_device_format_facts_ready=1 backend_selected_device_uid=coreaudio-prod-a backend_name_snapshot=Production_Device backend_actual_device_name=Production_Device_Renamed backend_handoff_write_count=2 backend_handoff_read_count=1 backend_handoff_overrun_frames=3 backend_handoff_underrun_frames=5 backend_callback_count=7 backend_accepted_frames=11 backend_rejected_frames=13 backend_state=guarded backend_message=coreaudio_writer_start_disabled active_renderer=equal_mono_31 requested_renderer=auto restart_required=0 restart_requested=0\n"
        )

        let result = try XCTUnwrap(state.backendDiagnosticsResult)
        XCTAssertTrue(result.available)
        XCTAssertTrue(result.dryRun)
        XCTAssertFalse(result.physicalProof)
        XCTAssertFalse(result.streamOpen)
        XCTAssertTrue(result.handoffReady)
        XCTAssertTrue(result.callbackReady)
        XCTAssertEqual(result.handoffCapacityFrames, 256)
        XCTAssertEqual(result.handoffAvailableFrames, 4)
        XCTAssertEqual(result.deviceOutputChannels, 64)
        XCTAssertEqual(result.deviceOutputBufferCount, 2)
        XCTAssertEqual(result.deviceMaxChannelsPerBuffer, 32)
        XCTAssertEqual(result.configuredChannelStart, 0)
        XCTAssertEqual(result.configuredChannelCount, 31)
        XCTAssertEqual(result.deviceNominalSampleRate, 48_000)
        XCTAssertTrue(result.deviceSampleRateMatch)
        XCTAssertTrue(result.deviceFormatFactsReady)
        XCTAssertEqual(result.selectedDeviceUID, "coreaudio-prod-a")
        XCTAssertEqual(result.nameSnapshot, "Production Device")
        XCTAssertEqual(result.actualDeviceName, "Production Device Renamed")
        XCTAssertEqual(result.handoffWriteCount, 2)
        XCTAssertEqual(result.handoffReadCount, 1)
        XCTAssertEqual(result.handoffOverrunFrames, 3)
        XCTAssertEqual(result.handoffUnderrunFrames, 5)
        XCTAssertEqual(result.callbackCount, 7)
        XCTAssertEqual(result.acceptedFrames, 11)
        XCTAssertEqual(result.rejectedFrames, 13)
        XCTAssertEqual(result.displayState, "guarded")
        XCTAssertEqual(result.message, "coreaudio_writer_start_disabled")
    }

    func testControlErrorReplyThrows() {
        XCTAssertThrowsError(try RendererControlClient.parseReply("error message=unknown_command\n"))
    }

    func testSocketPathDiscoveryFromRegistry() throws {
        let root = FileManager.default.temporaryDirectory
            .appendingPathComponent("vlc2ssgui-control-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: root) }
        try FileManager.default.createDirectory(at: root, withIntermediateDirectories: true)
        let registry = root.appendingPathComponent("provider-a.control")
        try "provider_id=provider-a\nsocket_path=/tmp/provider-a.sock\n".write(
            to: registry,
            atomically: true,
            encoding: .utf8
        )

        let client = RendererControlClient(providerID: "provider-a", registryDirectory: root)
        XCTAssertEqual(try client.socketPath(), "/tmp/provider-a.sock")
    }
}
