import Darwin
import Foundation

public struct RendererControlState: Equatable {
    public let isAvailable: Bool
    public let activeRendererID: String
    public let requestedMode: RendererMode
    public let restartRequired: Bool
    public let restartRequested: Bool
    public let routeTestResult: RendererRouteTestResult?
    public let productionProbeResult: RendererProductionProbeResult?
    public let monitorProbeResult: RendererProductionProbeResult?
    public let backendDiagnosticsResult: RendererBackendDiagnosticsResult?
    public let errorMessage: String

    public static let unavailable = RendererControlState(
        isAvailable: false,
        activeRendererID: "",
        requestedMode: .automatic,
        restartRequired: false,
        restartRequested: false,
        routeTestResult: nil,
        productionProbeResult: nil,
        monitorProbeResult: nil,
        backendDiagnosticsResult: nil,
        errorMessage: ""
    )
}

public struct RendererRouteTestTarget: Equatable {
    public let commandValue: String
    public let displayName: String

    public static func productionOutput(_ output: Int) -> RendererRouteTestTarget {
        let clamped = min(max(output, 1), 31)
        return RendererRouteTestTarget(
            commandValue: "production_\(clamped)",
            displayName: clamped == 31 ? "Output 31 Sub/LFE" : "Output \(clamped)"
        )
    }

    public static let productionAllSpatialLow = RendererRouteTestTarget(
        commandValue: "production_all_spatial_low",
        displayName: "All Spatial Low"
    )

    public static let productionSubLFE = RendererRouteTestTarget(
        commandValue: "production_sub_lfe",
        displayName: "Sub/LFE Only"
    )

    public static let monitorLR = RendererRouteTestTarget(
        commandValue: "monitor_lr approve=1",
        displayName: "Monitor L/R"
    )
}

public struct RendererRouteTestResult: Equatable {
    public let target: String
    public let route: String
    public let expectedRoute: String
    public let state: String
    public let result: String
    public let physicalProof: Bool
    public let channelIndex: UInt32
    public let channelStart: UInt32
    public let channelCount: UInt32
    public let startTimeUnixMS: UInt64
    public let stopTimeUnixMS: UInt64
    public let lowLevel: Bool
    public let operatorGateRequired: Bool
    public let operatorApproved: Bool
    public let message: String

    public var displayState: String {
        switch state {
        case "validation_only":
            return "validation only"
        case "operator_gated":
            return "operator approval required"
        case "ready_to_play":
            return "ready to play"
        case "played":
            return "played"
        case "failed":
            return "failed"
        case "unavailable":
            return "unavailable"
        default:
            return state.isEmpty ? "unavailable" : state
        }
    }

    public var channelRangeDescription: String {
        ActiveProfile.channelRangeDescription(start: channelStart, count: channelCount)
    }
}

public struct RendererProductionProbeResult: Equatable {
    public let state: String
    public let ready: Bool
    public let physicalProof: Bool
    public let formatFactsReady: Bool
    public let sampleRateMatch: Bool
    public let deviceUID: String
    public let deviceName: String
    public let outputChannels: UInt32
    public let outputBufferCount: UInt32
    public let maxChannelsPerBuffer: UInt32
    public let nominalSampleRate: Double
    public let channelStart: UInt32
    public let channelCount: UInt32
    public let message: String

    public var displayState: String {
        switch state {
        case "ready":
            return "ready"
        case "not_ready":
            return "not ready"
        case "unavailable":
            return "unavailable"
        default:
            return state.isEmpty ? "unavailable" : state
        }
    }

    public var channelRangeDescription: String {
        ActiveProfile.channelRangeDescription(start: channelStart, count: channelCount)
    }

    public var sampleRateDescription: String {
        nominalSampleRate > 0 ? "\(Int(nominalSampleRate.rounded())) Hz" : "unavailable"
    }

    public var formatFactsDescription: String {
        formatFactsReady ? "ready" : "unproven"
    }

    public var streamBufferDescription: String {
        guard outputBufferCount > 0 else {
            return "unavailable"
        }
        return "\(outputBufferCount) buffers / max \(maxChannelsPerBuffer) ch"
    }
}

public struct RendererBackendDiagnosticsResult: Equatable {
    public let available: Bool
    public let dryRun: Bool
    public let physicalProof: Bool
    public let streamOpen: Bool
    public let handoffReady: Bool
    public let callbackReady: Bool
    public let handoffCapacityFrames: UInt32
    public let handoffAvailableFrames: UInt32
    public let deviceOutputChannels: UInt32
    public let deviceOutputBufferCount: UInt32
    public let deviceMaxChannelsPerBuffer: UInt32
    public let configuredChannelStart: UInt32
    public let configuredChannelCount: UInt32
    public let deviceNominalSampleRate: Double
    public let deviceSampleRateMatch: Bool
    public let deviceFormatFactsReady: Bool
    public let selectedDeviceUID: String
    public let nameSnapshot: String
    public let actualDeviceName: String
    public let handoffWriteCount: UInt64
    public let handoffReadCount: UInt64
    public let handoffOverrunFrames: UInt64
    public let handoffUnderrunFrames: UInt64
    public let callbackCount: UInt64
    public let acceptedFrames: UInt64
    public let rejectedFrames: UInt64
    public let state: String
    public let message: String

    public var displayState: String {
        switch state {
        case "guarded":
            return "guarded"
        case "prepared":
            return "prepared"
        case "not_ready":
            return "not ready"
        case "unavailable":
            return "unavailable"
        default:
            return state.isEmpty ? "unavailable" : state
        }
    }
}

public struct RendererControlClient {
    public let providerID: String
    public let registryDirectory: URL

    public init(
        providerID: String,
        registryDirectory: URL = RendererControlClient.defaultRegistryDirectory()
    ) {
        self.providerID = providerID
        self.registryDirectory = registryDirectory
    }

    public static func defaultRegistryDirectory() -> URL {
        let tmp = ProcessInfo.processInfo.environment["TMPDIR"].flatMap { $0.isEmpty ? nil : $0 } ?? "/tmp"
        return URL(fileURLWithPath: tmp)
            .appendingPathComponent("vlc2ss/vlc-controls")
    }

    public func getRendererMode() throws -> RendererControlState {
        try sendAndParse(command: "get_renderer_mode")
    }

    public func setRendererMode(_ mode: RendererMode) throws -> RendererControlState {
        try sendAndParse(command: "set_renderer_mode \(mode.pluginValue)")
    }

    public func restartOutputIfRequired() throws -> RendererControlState {
        try sendAndParse(command: "restart_output_if_required")
    }

    public func reloadActiveProfile() throws -> RendererControlState {
        try sendAndParse(command: "reload_active_profile")
    }

    public func runRouteTest(_ target: RendererRouteTestTarget) throws -> RendererControlState {
        try sendAndParse(command: "route_test \(target.commandValue)")
    }

    public func probeProductionRoute() throws -> RendererControlState {
        try sendAndParse(command: "probe_production_route")
    }

    public func activateProductionRoute() throws -> RendererControlState {
        try sendAndParse(command: "activate_production_route")
    }

    public func probeMonitorRoute() throws -> RendererControlState {
        try sendAndParse(command: "probe_monitor_route")
    }

    public func backendDiagnostics() throws -> RendererControlState {
        try sendAndParse(command: "backend_diagnostics")
    }

    public func socketPath() throws -> String {
        guard !providerID.isEmpty else {
            throw RendererControlError.missingProvider
        }
        let registryFile = registryDirectory.appendingPathComponent("\(providerID).control")
        let text = try String(contentsOf: registryFile, encoding: .utf8)
        for line in text.split(whereSeparator: \.isNewline) {
            if line.hasPrefix("socket_path=") {
                let value = line.dropFirst("socket_path=".count)
                if !value.isEmpty {
                    return String(value)
                }
            }
        }
        throw RendererControlError.missingSocketPath
    }

    public static func parseReply(_ response: String) throws -> RendererControlState {
        if response.hasPrefix("error ") {
            let tokens = tokenMap(response)
            throw RendererControlError.commandFailed(tokens["message"] ?? "command_failed")
        }
        guard response.hasPrefix("ok ") else {
            throw RendererControlError.invalidReply(response)
        }
        let tokens = tokenMap(response)
        let routeTestResult = parseRouteTestResult(tokens)
        let coreAudioProbeResult = parseCoreAudioProbeResult(tokens)
        let backendDiagnosticsResult = parseBackendDiagnosticsResult(tokens)
        let probeRoute = tokens["probe_route"] ?? "production"
        let productionProbeResult =
            probeRoute == "monitor" ? nil : coreAudioProbeResult
        let monitorProbeResult =
            probeRoute == "monitor" ? coreAudioProbeResult : nil
        return RendererControlState(
            isAvailable: true,
            activeRendererID: tokens["active_renderer"] ?? "",
            requestedMode: RendererMode(pluginValue: tokens["requested_renderer"] ?? "auto"),
            restartRequired: tokens["restart_required"] == "1",
            restartRequested: tokens["restart_requested"] == "1",
            routeTestResult: routeTestResult,
            productionProbeResult: productionProbeResult,
            monitorProbeResult: monitorProbeResult,
            backendDiagnosticsResult: backendDiagnosticsResult,
            errorMessage: ""
        )
    }

    private func sendAndParse(command: String) throws -> RendererControlState {
        let response = try send(command: command, socketPath: try socketPath())
        return try Self.parseReply(response)
    }

    private func send(command: String, socketPath: String) throws -> String {
        let fd = Darwin.socket(AF_UNIX, SOCK_STREAM, 0)
        guard fd >= 0 else {
            throw RendererControlError.socketFailed(errno)
        }
        defer { Darwin.close(fd) }

        var address = sockaddr_un()
        address.sun_family = sa_family_t(AF_UNIX)
        let pathBytes = Array(socketPath.utf8CString)
        let pathCapacity = MemoryLayout.size(ofValue: address.sun_path)
        guard pathBytes.count <= pathCapacity else {
            throw RendererControlError.socketPathTooLong
        }
        withUnsafeMutablePointer(to: &address.sun_path) { pointer in
            pointer.withMemoryRebound(to: CChar.self, capacity: pathCapacity) { rebound in
                for index in 0..<pathCapacity {
                    rebound[index] = 0
                }
                for index in 0..<pathBytes.count {
                    rebound[index] = pathBytes[index]
                }
            }
        }

        let connected = withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) { sockaddrPointer in
                Darwin.connect(fd, sockaddrPointer, socklen_t(MemoryLayout<sockaddr_un>.size))
            }
        }
        guard connected == 0 else {
            throw RendererControlError.connectFailed(errno)
        }

        let request = Array((command + "\n").utf8)
        let written = request.withUnsafeBytes { rawBuffer in
            Darwin.write(fd, rawBuffer.baseAddress, rawBuffer.count)
        }
        guard written == request.count else {
            throw RendererControlError.writeFailed(errno)
        }

        var buffer = [UInt8](repeating: 0, count: 4_096)
        let count = buffer.withUnsafeMutableBytes { rawBuffer in
            Darwin.read(fd, rawBuffer.baseAddress, rawBuffer.count - 1)
        }
        guard count > 0 else {
            throw RendererControlError.readFailed(errno)
        }
        return String(decoding: buffer[0..<count], as: UTF8.self)
    }

    private static func tokenMap(_ response: String) -> [String: String] {
        var tokens: [String: String] = [:]
        for token in response.split(whereSeparator: { $0 == " " || $0 == "\n" || $0 == "\r" }) {
            guard let equals = token.firstIndex(of: "=") else {
                continue
            }
            let key = token[..<equals]
            let value = token[token.index(after: equals)...]
            tokens[String(key)] = String(value)
        }
        return tokens
    }

    private static func parseRouteTestResult(_ tokens: [String: String]) -> RendererRouteTestResult? {
        guard tokens["route_test"] == "1" else {
            return nil
        }
        return RendererRouteTestResult(
            target: tokens["route_test_target"] ?? "",
            route: tokens["route_test_route"] ?? "",
            expectedRoute: tokens["route_test_expected_route"]?.replacingOccurrences(of: "_", with: " ") ?? "",
            state: tokens["route_test_state"] ?? "",
            result: tokens["route_test_result"] ?? "",
            physicalProof: tokens["physical_proof"] == "1",
            channelIndex: UInt32(tokens["route_test_channel_index"] ?? "") ?? 0,
            channelStart: UInt32(tokens["route_test_start"] ?? "") ?? 0,
            channelCount: UInt32(tokens["route_test_count"] ?? "") ?? 0,
            startTimeUnixMS: UInt64(tokens["route_test_start_time_unix_ms"] ?? "") ?? 0,
            stopTimeUnixMS: UInt64(tokens["route_test_stop_time_unix_ms"] ?? "") ?? 0,
            lowLevel: tokens["route_test_low_level"] == "1",
            operatorGateRequired: tokens["route_test_operator_gate_required"] == "1",
            operatorApproved: tokens["route_test_operator_approved"] == "1",
            message: tokens["message"] ?? ""
        )
    }

    private static func parseCoreAudioProbeResult(_ tokens: [String: String]) -> RendererProductionProbeResult? {
        guard tokens["coreaudio_probe"] == "1" else {
            return nil
        }
        return RendererProductionProbeResult(
            state: tokens["probe_state"] ?? "",
            ready: tokens["probe_ready"] == "1",
            physicalProof: tokens["physical_proof"] == "1",
            formatFactsReady: tokens["probe_format_facts_ready"] == "1",
            sampleRateMatch: tokens["probe_sample_rate_match"] == "1",
            deviceUID: tokens["probe_device_uid"] ?? "",
            deviceName: tokens["probe_device_name"]?.replacingOccurrences(of: "_", with: " ") ?? "",
            outputChannels: UInt32(tokens["probe_output_channels"] ?? "") ?? 0,
            outputBufferCount: UInt32(tokens["probe_output_buffers"] ?? "") ?? 0,
            maxChannelsPerBuffer: UInt32(tokens["probe_max_channels_per_buffer"] ?? "") ?? 0,
            nominalSampleRate: Double(tokens["probe_nominal_sample_rate"] ?? "") ?? 0,
            channelStart: UInt32(tokens["probe_start"] ?? "") ?? 0,
            channelCount: UInt32(tokens["probe_count"] ?? "") ?? 0,
            message: tokens["message"] ?? ""
        )
    }

    private static func parseBackendDiagnosticsResult(_ tokens: [String: String]) -> RendererBackendDiagnosticsResult? {
        guard tokens["backend_diagnostics"] == "1" else {
            return nil
        }
        return RendererBackendDiagnosticsResult(
            available: tokens["backend_diagnostics_available"] == "1",
            dryRun: tokens["backend_dry_run"] == "1",
            physicalProof: tokens["physical_proof"] == "1",
            streamOpen: tokens["backend_stream_open"] == "1",
            handoffReady: tokens["backend_handoff_ready"] == "1",
            callbackReady: tokens["backend_callback_ready"] == "1",
            handoffCapacityFrames: UInt32(tokens["backend_handoff_capacity_frames"] ?? "") ?? 0,
            handoffAvailableFrames: UInt32(tokens["backend_handoff_available_frames"] ?? "") ?? 0,
            deviceOutputChannels: UInt32(tokens["backend_device_output_channels"] ?? "") ?? 0,
            deviceOutputBufferCount: UInt32(tokens["backend_device_output_buffer_count"] ?? "") ?? 0,
            deviceMaxChannelsPerBuffer: UInt32(tokens["backend_device_max_channels_per_buffer"] ?? "") ?? 0,
            configuredChannelStart: UInt32(tokens["backend_configured_channel_start"] ?? "") ?? 0,
            configuredChannelCount: UInt32(tokens["backend_configured_channel_count"] ?? "") ?? 0,
            deviceNominalSampleRate: Double(tokens["backend_device_nominal_sample_rate"] ?? "") ?? 0,
            deviceSampleRateMatch: tokens["backend_device_sample_rate_match"] == "1",
            deviceFormatFactsReady: tokens["backend_device_format_facts_ready"] == "1",
            selectedDeviceUID: tokens["backend_selected_device_uid"] ?? "",
            nameSnapshot: tokens["backend_name_snapshot"]?.replacingOccurrences(of: "_", with: " ") ?? "",
            actualDeviceName: tokens["backend_actual_device_name"]?.replacingOccurrences(of: "_", with: " ") ?? "",
            handoffWriteCount: UInt64(tokens["backend_handoff_write_count"] ?? "") ?? 0,
            handoffReadCount: UInt64(tokens["backend_handoff_read_count"] ?? "") ?? 0,
            handoffOverrunFrames: UInt64(tokens["backend_handoff_overrun_frames"] ?? "") ?? 0,
            handoffUnderrunFrames: UInt64(tokens["backend_handoff_underrun_frames"] ?? "") ?? 0,
            callbackCount: UInt64(tokens["backend_callback_count"] ?? "") ?? 0,
            acceptedFrames: UInt64(tokens["backend_accepted_frames"] ?? "") ?? 0,
            rejectedFrames: UInt64(tokens["backend_rejected_frames"] ?? "") ?? 0,
            state: tokens["backend_state"] ?? "",
            message: tokens["backend_message"] ?? ""
        )
    }
}

public enum RendererControlError: Error, Equatable, LocalizedError {
    case missingProvider
    case missingSocketPath
    case socketPathTooLong
    case socketFailed(Int32)
    case connectFailed(Int32)
    case writeFailed(Int32)
    case readFailed(Int32)
    case commandFailed(String)
    case invalidReply(String)

    public var errorDescription: String? {
        switch self {
        case .missingProvider:
            return "provider unavailable"
        case .missingSocketPath:
            return "control socket unavailable"
        case .socketPathTooLong:
            return "control socket path is too long"
        case .socketFailed(let error):
            return "socket failed: \(String(cString: strerror(error)))"
        case .connectFailed(let error):
            return "control connect failed: \(String(cString: strerror(error)))"
        case .writeFailed(let error):
            return "control write failed: \(String(cString: strerror(error)))"
        case .readFailed(let error):
            return "control read failed: \(String(cString: strerror(error)))"
        case .commandFailed(let message):
            return message
        case .invalidReply(let reply):
            return "invalid control reply: \(reply)"
        }
    }
}

private extension RendererMode {
    init(pluginValue: String) {
        self = pluginValue == "equal_mono_31" ? .allMono : .automatic
    }
}
