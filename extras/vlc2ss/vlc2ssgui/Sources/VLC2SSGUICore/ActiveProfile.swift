import Foundation

public enum VUMeterVisualStyle: String, Codable, CaseIterable, Identifiable, Sendable {
    case prismGlow = "Prism Glow"
    case classicSpectrum = "Classic Spectrum"
    case ledBars = "LED Bars"
    case mirror = "Mirror"

    public static let defaultStyle: VUMeterVisualStyle = .prismGlow

    public var id: String { rawValue }
}

public enum ActiveProfileValidationError: LocalizedError, Equatable {
    case invalidProductionRange
    case invalidMonitorRange
    case productionMonitorChannelOverlap

    public var errorDescription: String? {
        switch self {
        case .invalidProductionRange:
            return "Production route channel range is invalid."
        case .invalidMonitorRange:
            return "Monitor route channel range is invalid."
        case .productionMonitorChannelOverlap:
            return "Production and Monitor routes overlap on the same CoreAudio device."
        }
    }
}

public struct ActiveProfile: Codable, Equatable {
    public static let currentSchemaVersion = 1
    public static let monitorDownmixPolicyID = "dolby-loro-minus3db-v1"
    public static let monitorDownmixPolicyDisplayName = "Dolby Lo/Ro -3 dB"

    public var schemaVersion: Int
    public var rendererID: String
    public var rendererMode: String
    public var productionCoreAudioDeviceUID: String
    public var productionCoreAudioDeviceNameSnapshot: String
    public var productionOutputChannelStart: UInt32
    public var productionOutputChannelCount: UInt32
    public var monitorEnabled: Bool
    public var monitorCoreAudioDeviceUID: String
    public var monitorCoreAudioDeviceNameSnapshot: String
    public var monitorOutputChannelStart: UInt32
    public var monitorOutputChannelCount: UInt32
    public var monitorDownmixPolicy: String
    public var sampleRatePolicy: String
    public var bufferPolicy: String
    public var fallbackPolicy: String
    public var telemetryEnabled: Bool
    public var vuMeterStyle: VUMeterVisualStyle

    public init(
        schemaVersion: Int = ActiveProfile.currentSchemaVersion,
        rendererID: String = "auto",
        rendererMode: String = "auto",
        productionCoreAudioDeviceUID: String = OutputSoundDevice.notSetID,
        productionCoreAudioDeviceNameSnapshot: String = OutputSoundDevice.notSet.name,
        productionOutputChannelStart: UInt32 = 0,
        productionOutputChannelCount: UInt32 = 31,
        monitorEnabled: Bool = true,
        monitorCoreAudioDeviceUID: String = OutputSoundDevice.systemDefaultID,
        monitorCoreAudioDeviceNameSnapshot: String = OutputSoundDevice.systemDefault.name,
        monitorOutputChannelStart: UInt32 = 0,
        monitorOutputChannelCount: UInt32 = 2,
        monitorDownmixPolicy: String = ActiveProfile.monitorDownmixPolicyID,
        sampleRatePolicy: String = "follow-vlc",
        bufferPolicy: String = "vlc-default",
        fallbackPolicy: String = "fail-closed",
        telemetryEnabled: Bool = true,
        vuMeterStyle: VUMeterVisualStyle = .defaultStyle
    ) {
        self.schemaVersion = schemaVersion
        self.rendererID = rendererID
        self.rendererMode = rendererMode
        self.productionCoreAudioDeviceUID = productionCoreAudioDeviceUID
        self.productionCoreAudioDeviceNameSnapshot = productionCoreAudioDeviceNameSnapshot
        self.productionOutputChannelStart = productionOutputChannelStart
        self.productionOutputChannelCount = productionOutputChannelCount
        self.monitorEnabled = monitorEnabled
        self.monitorCoreAudioDeviceUID = monitorCoreAudioDeviceUID
        self.monitorCoreAudioDeviceNameSnapshot = monitorCoreAudioDeviceNameSnapshot
        self.monitorOutputChannelStart = monitorOutputChannelStart
        self.monitorOutputChannelCount = monitorOutputChannelCount
        self.monitorDownmixPolicy = monitorDownmixPolicy
        self.sampleRatePolicy = sampleRatePolicy
        self.bufferPolicy = bufferPolicy
        self.fallbackPolicy = fallbackPolicy
        self.telemetryEnabled = telemetryEnabled
        self.vuMeterStyle = vuMeterStyle
    }

    public static var standard: ActiveProfile {
        ActiveProfile()
    }

    public static func defaultProfile(devices: [OutputSoundDevice]) -> ActiveProfile {
        let defaultProductionID = OutputSoundDeviceInventory
            .defaultSonicSphereDevice(in: devices)?
            .id ?? OutputSoundDevice.notSetID
        return ActiveProfile().updatingProductionDevice(
            id: defaultProductionID,
            devices: devices
        )
    }

    public var productionChannelRangeDescription: String {
        Self.channelRangeDescription(
            start: productionOutputChannelStart,
            count: productionOutputChannelCount
        )
    }

    public var monitorChannelRangeDescription: String {
        Self.channelRangeDescription(
            start: monitorOutputChannelStart,
            count: monitorOutputChannelCount
        )
    }

    public func updatingProductionDevice(id: String, devices: [OutputSoundDevice]) -> ActiveProfile {
        var copy = self
        copy.productionCoreAudioDeviceUID = Self.normalizedProductionDeviceID(id)
        copy.productionCoreAudioDeviceNameSnapshot = Self.deviceNameSnapshot(
            id: copy.productionCoreAudioDeviceUID,
            currentSnapshot: productionCoreAudioDeviceNameSnapshot,
            devices: devices
        )
        return copy
    }

    public func updatingMonitorEnabled(_ isEnabled: Bool) -> ActiveProfile {
        var copy = self
        copy.monitorEnabled = true
        return copy
    }

    public func updatingMonitorDevice(id: String, devices: [OutputSoundDevice]) -> ActiveProfile {
        var copy = self
        copy.monitorEnabled = true
        copy.monitorCoreAudioDeviceUID = Self.normalizedMonitorDeviceID(id)
        copy.monitorCoreAudioDeviceNameSnapshot = Self.deviceNameSnapshot(
            id: copy.monitorCoreAudioDeviceUID,
            currentSnapshot: monitorCoreAudioDeviceNameSnapshot,
            devices: devices
        )
        return copy
    }

    public func updatingVUMeterStyle(_ style: VUMeterVisualStyle) -> ActiveProfile {
        var copy = self
        copy.vuMeterStyle = style
        return copy
    }

    public func normalizedForCurrentDefaults(devices: [OutputSoundDevice]) -> ActiveProfile {
        var copy = self
        copy.monitorEnabled = true
        copy.monitorDownmixPolicy = Self.monitorDownmixPolicyID
        copy.monitorCoreAudioDeviceUID = Self.normalizedMonitorDeviceID(copy.monitorCoreAudioDeviceUID)
        copy.monitorCoreAudioDeviceNameSnapshot = Self.deviceNameSnapshot(
            id: copy.monitorCoreAudioDeviceUID,
            currentSnapshot: copy.monitorCoreAudioDeviceNameSnapshot,
            devices: devices
        )

        let productionID = copy.productionCoreAudioDeviceUID
        if productionID.isEmpty || productionID == OutputSoundDevice.systemDefaultID {
            if let dante = OutputSoundDeviceInventory.defaultSonicSphereDevice(in: devices) {
                copy.productionCoreAudioDeviceUID = dante.id
                copy.productionCoreAudioDeviceNameSnapshot = dante.name
            } else {
                copy.productionCoreAudioDeviceUID = OutputSoundDevice.notSetID
                copy.productionCoreAudioDeviceNameSnapshot = OutputSoundDevice.notSet.name
            }
        } else {
            copy.productionCoreAudioDeviceUID = Self.normalizedProductionDeviceID(productionID)
            copy.productionCoreAudioDeviceNameSnapshot = Self.deviceNameSnapshot(
                id: copy.productionCoreAudioDeviceUID,
                currentSnapshot: copy.productionCoreAudioDeviceNameSnapshot,
                devices: devices
            )
        }
        return copy
    }

    public func validateRouteContract() throws {
        guard Self.rangeEnd(
            start: productionOutputChannelStart,
            count: productionOutputChannelCount
        ) != nil else {
            throw ActiveProfileValidationError.invalidProductionRange
        }
        guard Self.rangeEnd(
            start: monitorOutputChannelStart,
            count: monitorOutputChannelCount
        ) != nil else {
            throw ActiveProfileValidationError.invalidMonitorRange
        }
        if productionCoreAudioDeviceUID != OutputSoundDevice.notSetID &&
            productionCoreAudioDeviceUID == monitorCoreAudioDeviceUID &&
            Self.rangesOverlap(
                aStart: productionOutputChannelStart,
                aCount: productionOutputChannelCount,
                bStart: monitorOutputChannelStart,
                bCount: monitorOutputChannelCount
            ) {
            throw ActiveProfileValidationError.productionMonitorChannelOverlap
        }
    }

    public var routeContractStatus: String {
        do {
            try validateRouteContract()
            return "valid"
        } catch {
            return error.localizedDescription
        }
    }

    public var routeContractIsValid: Bool {
        (try? validateRouteContract()) != nil
    }

    public static func channelRangeDescription(start: UInt32, count: UInt32) -> String {
        guard count > 0 else {
            return "no channels"
        }
        let first = start + 1
        let last = start + count
        return first == last ? "ch \(first)" : "ch \(first)-\(last)"
    }

    private static func rangeEnd(start: UInt32, count: UInt32) -> UInt32? {
        guard count > 0, start <= UInt32.max - count else {
            return nil
        }
        return start + count
    }

    private static func rangesOverlap(aStart: UInt32, aCount: UInt32, bStart: UInt32, bCount: UInt32) -> Bool {
        guard let aEnd = rangeEnd(start: aStart, count: aCount),
              let bEnd = rangeEnd(start: bStart, count: bCount) else {
            return false
        }
        return aStart < bEnd && bStart < aEnd
    }

    private static func normalizedProductionDeviceID(_ id: String) -> String {
        id.isEmpty ? OutputSoundDevice.notSetID : id
    }

    private static func normalizedMonitorDeviceID(_ id: String) -> String {
        id.isEmpty || id == OutputSoundDevice.notSetID ? OutputSoundDevice.systemDefaultID : id
    }

    private static func deviceNameSnapshot(
        id: String,
        currentSnapshot: String,
        devices: [OutputSoundDevice]
    ) -> String {
        if id == OutputSoundDevice.systemDefaultID {
            return OutputSoundDevice.systemDefault.name
        }
        if id == OutputSoundDevice.notSetID {
            return OutputSoundDevice.notSet.name
        }
        if let device = devices.first(where: { $0.id == id }) {
            return device.name
        }
        return currentSnapshot.isEmpty ? "Unavailable Device" : currentSnapshot
    }

    private enum CodingKeys: String, CodingKey {
        case schemaVersion = "schema_version"
        case rendererID = "renderer_id"
        case rendererMode = "renderer_mode"
        case productionCoreAudioDeviceUID = "production_coreaudio_device_uid"
        case productionCoreAudioDeviceNameSnapshot = "production_coreaudio_device_name_snapshot"
        case productionOutputChannelStart = "production_output_channel_start"
        case productionOutputChannelCount = "production_output_channel_count"
        case monitorEnabled = "monitor_enabled"
        case monitorCoreAudioDeviceUID = "monitor_coreaudio_device_uid"
        case monitorCoreAudioDeviceNameSnapshot = "monitor_coreaudio_device_name_snapshot"
        case monitorOutputChannelStart = "monitor_output_channel_start"
        case monitorOutputChannelCount = "monitor_output_channel_count"
        case monitorDownmixPolicy = "monitor_downmix_policy"
        case sampleRatePolicy = "sample_rate_policy"
        case bufferPolicy = "buffer_policy"
        case fallbackPolicy = "fallback_policy"
        case telemetryEnabled = "telemetry_enabled"
        case vuMeterStyle = "vu_meter_style"
    }

    public init(from decoder: Decoder) throws {
        let container = try decoder.container(keyedBy: CodingKeys.self)
        schemaVersion = try container.decode(Int.self, forKey: .schemaVersion)
        rendererID = try container.decode(String.self, forKey: .rendererID)
        rendererMode = try container.decode(String.self, forKey: .rendererMode)
        productionCoreAudioDeviceUID = try container.decode(String.self, forKey: .productionCoreAudioDeviceUID)
        productionCoreAudioDeviceNameSnapshot = try container.decode(String.self, forKey: .productionCoreAudioDeviceNameSnapshot)
        productionOutputChannelStart = try container.decode(UInt32.self, forKey: .productionOutputChannelStart)
        productionOutputChannelCount = try container.decode(UInt32.self, forKey: .productionOutputChannelCount)
        monitorEnabled = try container.decode(Bool.self, forKey: .monitorEnabled)
        monitorCoreAudioDeviceUID = try container.decode(String.self, forKey: .monitorCoreAudioDeviceUID)
        monitorCoreAudioDeviceNameSnapshot = try container.decode(String.self, forKey: .monitorCoreAudioDeviceNameSnapshot)
        monitorOutputChannelStart = try container.decode(UInt32.self, forKey: .monitorOutputChannelStart)
        monitorOutputChannelCount = try container.decode(UInt32.self, forKey: .monitorOutputChannelCount)
        monitorDownmixPolicy = try container.decode(String.self, forKey: .monitorDownmixPolicy)
        sampleRatePolicy = try container.decode(String.self, forKey: .sampleRatePolicy)
        bufferPolicy = try container.decode(String.self, forKey: .bufferPolicy)
        fallbackPolicy = try container.decode(String.self, forKey: .fallbackPolicy)
        telemetryEnabled = try container.decode(Bool.self, forKey: .telemetryEnabled)
        let styleName = try container.decodeIfPresent(String.self, forKey: .vuMeterStyle)
        vuMeterStyle = styleName.flatMap(VUMeterVisualStyle.init(rawValue:)) ?? .defaultStyle
    }

    public func encode(to encoder: Encoder) throws {
        var container = encoder.container(keyedBy: CodingKeys.self)
        try container.encode(schemaVersion, forKey: .schemaVersion)
        try container.encode(rendererID, forKey: .rendererID)
        try container.encode(rendererMode, forKey: .rendererMode)
        try container.encode(productionCoreAudioDeviceUID, forKey: .productionCoreAudioDeviceUID)
        try container.encode(productionCoreAudioDeviceNameSnapshot, forKey: .productionCoreAudioDeviceNameSnapshot)
        try container.encode(productionOutputChannelStart, forKey: .productionOutputChannelStart)
        try container.encode(productionOutputChannelCount, forKey: .productionOutputChannelCount)
        try container.encode(monitorEnabled, forKey: .monitorEnabled)
        try container.encode(monitorCoreAudioDeviceUID, forKey: .monitorCoreAudioDeviceUID)
        try container.encode(monitorCoreAudioDeviceNameSnapshot, forKey: .monitorCoreAudioDeviceNameSnapshot)
        try container.encode(monitorOutputChannelStart, forKey: .monitorOutputChannelStart)
        try container.encode(monitorOutputChannelCount, forKey: .monitorOutputChannelCount)
        try container.encode(monitorDownmixPolicy, forKey: .monitorDownmixPolicy)
        try container.encode(sampleRatePolicy, forKey: .sampleRatePolicy)
        try container.encode(bufferPolicy, forKey: .bufferPolicy)
        try container.encode(fallbackPolicy, forKey: .fallbackPolicy)
        try container.encode(telemetryEnabled, forKey: .telemetryEnabled)
        try container.encode(vuMeterStyle.rawValue, forKey: .vuMeterStyle)
    }
}

public struct ActiveProfileStore {
    public let profileURL: URL
    public let fileManager: FileManager

    public init(
        profileURL: URL = AppPaths.activeProfileURL,
        fileManager: FileManager = .default
    ) {
        self.profileURL = profileURL
        self.fileManager = fileManager
    }

    public func load(devices: [OutputSoundDevice] = []) -> ActiveProfile {
        (try? loadProfile(devices: devices)) ?? ActiveProfile.defaultProfile(devices: devices)
    }

    public func loadOrCreateDefault(devices: [OutputSoundDevice] = []) throws -> ActiveProfile {
        guard fileManager.fileExists(atPath: profileURL.path) else {
            let profile = ActiveProfile.defaultProfile(devices: devices)
            try save(profile)
            return profile
        }
        let decoded = try decodeProfile()
        let normalized = decoded.normalizedForCurrentDefaults(devices: devices)
        try normalized.validateRouteContract()
        if normalized != decoded {
            try save(normalized)
        }
        return normalized
    }

    public func loadProfile(devices: [OutputSoundDevice] = []) throws -> ActiveProfile {
        guard fileManager.fileExists(atPath: profileURL.path) else {
            return ActiveProfile.defaultProfile(devices: devices)
        }
        let profile = try decodeProfile().normalizedForCurrentDefaults(devices: devices)
        try profile.validateRouteContract()
        return profile
    }

    private func decodeProfile() throws -> ActiveProfile {
        let data = try Data(contentsOf: profileURL)
        return try Self.decoder.decode(ActiveProfile.self, from: data)
    }

    public func save(_ profile: ActiveProfile) throws {
        let profile = profile.normalizedForCurrentDefaults(devices: [])
        try profile.validateRouteContract()
        let parent = profileURL.deletingLastPathComponent()
        try fileManager.createDirectory(at: parent, withIntermediateDirectories: true)
        let data = try Self.encoder.encode(profile)
        try data.write(to: profileURL, options: [.atomic])
    }

    private static var encoder: JSONEncoder {
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        return encoder
    }

    private static var decoder: JSONDecoder {
        JSONDecoder()
    }
}
