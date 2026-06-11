import Foundation

public enum VUMeterBankID: String, Equatable {
    case input
    case monitor
    case sonicSphere
}

public struct VUMeterBankData: Equatable {
    public let id: VUMeterBankID
    public let title: String
    public let role: VUMeterSignalRole
    public let expectedCount: Int
    public let rawLevels: [TelemetryLevel]
    public let labels: [String]
    public let isTelemetryBacked: Bool

    public init(
        id: VUMeterBankID,
        title: String,
        role: VUMeterSignalRole,
        expectedCount: Int,
        rawLevels: [TelemetryLevel],
        labels: [String],
        isTelemetryBacked: Bool
    ) {
        self.id = id
        self.title = title
        self.role = role
        self.expectedCount = max(0, expectedCount)
        self.rawLevels = rawLevels
        self.labels = labels
        self.isTelemetryBacked = isTelemetryBacked
    }

    public var paddedRawLevels: [TelemetryLevel] {
        (0..<expectedCount).map { index in
            index < rawLevels.count ? rawLevels[index] : TelemetryLevel()
        }
    }

    public func displayLevels(settings: VUMeterDisplaySettings = .defaultSettings) -> [TelemetryLevel] {
        let clampedSettings = settings.clamped()
        return paddedRawLevels.map { level in
            clampedSettings.displayLevel(for: level, role: role)
        }
    }

    public func hasDisplayActivity(
        settings: VUMeterDisplaySettings = .defaultSettings,
        threshold: Double = 0.0001
    ) -> Bool {
        displayLevels(settings: settings).contains { $0.displayActivity > threshold }
    }
}

public struct VUMeterDataModel: Equatable {
    public static let inputExpectedCount = VLCMappedInputLayout.displayChannelCount
    public static let monitorExpectedCount = 2
    public static let sonicSphereExpectedCount = 31

    public let input: VUMeterBankData
    public let monitor: VUMeterBankData
    public let sonicSphere: VUMeterBankData

    public init(snapshot: TelemetrySnapshot) {
        let telemetryBacked = snapshot.status == .active

        input = Self.makeBank(
            id: .input,
            title: "Input",
            role: .input,
            expectedCount: Self.inputExpectedCount,
            levels: telemetryBacked ? snapshot.inputLevels : [],
            labelProvider: VUMeterChannelLabels.input(index:),
            isTelemetryBacked: telemetryBacked
        )
        monitor = Self.makeBank(
            id: .monitor,
            title: "Output 1 Monitor",
            role: .monitor,
            expectedCount: Self.monitorExpectedCount,
            levels: telemetryBacked ? snapshot.monitorLevels : [],
            labelProvider: VUMeterChannelLabels.monitor(index:),
            isTelemetryBacked: telemetryBacked
        )
        sonicSphere = Self.makeBank(
            id: .sonicSphere,
            title: "Sonic Sphere Analysis Meter",
            role: .sonicSphere,
            expectedCount: Self.sonicSphereExpectedCount,
            levels: telemetryBacked ? snapshot.outputLevels : [],
            labelProvider: VUMeterChannelLabels.sonicSphere(index:),
            isTelemetryBacked: telemetryBacked
        )
    }

    private static func makeBank(
        id: VUMeterBankID,
        title: String,
        role: VUMeterSignalRole,
        expectedCount: Int,
        levels: [TelemetryLevel],
        labelProvider: (Int) -> String,
        isTelemetryBacked: Bool
    ) -> VUMeterBankData {
        let expectedCount = max(0, expectedCount)
        return VUMeterBankData(
            id: id,
            title: title,
            role: role,
            expectedCount: expectedCount,
            rawLevels: Array(levels.prefix(expectedCount)),
            labels: (0..<expectedCount).map(labelProvider),
            isTelemetryBacked: isTelemetryBacked
        )
    }
}

public struct MeterLevelPublishSignature: Equatable {
    public let samplePeakLinear: Double
    public let rmsLinear: Double
    public let clipCount: UInt64
    public let nonfiniteCount: UInt64

    public init(level: TelemetryLevel) {
        samplePeakLinear = level.peakSinceLastReadLinear
        rmsLinear = level.smoothedRMSLinear
        clipCount = level.clippedSinceLastRead ? level.clipCount : 0
        nonfiniteCount = level.nonfiniteCount
    }
}

public struct MeterFrameSignature: Equatable {
    public let status: ProviderState
    public let transportIsActive: Bool
    public let providerID: String
    public let writerPID: UInt32
    public let schemaVersion: UInt32
    public let rendererID: String
    public let backendName: String
    public let inputLayoutName: String
    public let sampleRate: UInt32
    public let inputChannelCount: UInt32
    public let outputChannelCount: UInt32
    public let productionRouteState: String
    public let productionDeviceName: String
    public let productionChannelStart: UInt32
    public let productionChannelCount: UInt32
    public let monitorRouteState: String
    public let monitorDeviceName: String
    public let monitorChannelStart: UInt32
    public let monitorChannelCount: UInt32
    public let monitorDownmixPolicy: String
    public let streamGeneration: UInt64
    public let underrunCount: UInt64
    public let overrunCount: UInt64
    public let fileRingOverrunCount: UInt64
    public let levelStatsDropCount: UInt64
    public let backendDiagnosticsAvailable: Bool
    public let backendDryRun: Bool
    public let backendPhysicalProof: Bool
    public let backendStreamOpen: Bool
    public let backendHandoffReady: Bool
    public let backendCallbackReady: Bool
    public let backendHandoffCapacityFrames: UInt32
    public let backendHandoffOverrunFrames: UInt64
    public let backendHandoffUnderrunFrames: UInt64
    public let backendRejectedFrames: UInt64
    public let errorMessage: String
    public let readError: String
    public let inputLevels: [MeterLevelPublishSignature]
    public let outputLevels: [MeterLevelPublishSignature]
    public let monitorLevels: [MeterLevelPublishSignature]

    public init(snapshot: TelemetrySnapshot) {
        status = snapshot.status
        transportIsActive = snapshot.isActiveTransport
        providerID = snapshot.providerID
        writerPID = snapshot.writerPID
        schemaVersion = snapshot.schemaVersion
        rendererID = snapshot.rendererID
        backendName = snapshot.backendName
        inputLayoutName = snapshot.inputLayoutName
        sampleRate = snapshot.sampleRate
        inputChannelCount = snapshot.inputChannelCount
        outputChannelCount = snapshot.outputChannelCount
        productionRouteState = snapshot.productionRouteState
        productionDeviceName = snapshot.productionDeviceName
        productionChannelStart = snapshot.productionChannelStart
        productionChannelCount = snapshot.productionChannelCount
        monitorRouteState = snapshot.monitorRouteState
        monitorDeviceName = snapshot.monitorDeviceName
        monitorChannelStart = snapshot.monitorChannelStart
        monitorChannelCount = snapshot.monitorChannelCount
        monitorDownmixPolicy = snapshot.monitorDownmixPolicy
        streamGeneration = snapshot.streamGeneration
        underrunCount = snapshot.underrunCount
        overrunCount = snapshot.overrunCount
        fileRingOverrunCount = snapshot.fileRingOverrunCount
        levelStatsDropCount = snapshot.levelStatsDropCount
        backendDiagnosticsAvailable = snapshot.backendDiagnosticsAvailable
        backendDryRun = snapshot.backendDryRun
        backendPhysicalProof = snapshot.backendPhysicalProof
        backendStreamOpen = snapshot.backendStreamOpen
        backendHandoffReady = snapshot.backendHandoffReady
        backendCallbackReady = snapshot.backendCallbackReady
        backendHandoffCapacityFrames = snapshot.backendHandoffCapacityFrames
        backendHandoffOverrunFrames = snapshot.backendHandoffOverrunFrames
        backendHandoffUnderrunFrames = snapshot.backendHandoffUnderrunFrames
        backendRejectedFrames = snapshot.backendRejectedFrames
        errorMessage = snapshot.errorMessage
        readError = snapshot.readError
        inputLevels = snapshot.inputLevels.map(MeterLevelPublishSignature.init(level:))
        outputLevels = snapshot.outputLevels.map(MeterLevelPublishSignature.init(level:))
        monitorLevels = snapshot.monitorLevels.map(MeterLevelPublishSignature.init(level:))
    }
}

public enum MeterPublishDecision {
    public static func shouldPublish(current: TelemetrySnapshot, next: TelemetrySnapshot) -> Bool {
        MeterFrameSignature(snapshot: current) != MeterFrameSignature(snapshot: next)
    }

    public static func shouldAnimate(_ bank: VUMeterBankData, settings: VUMeterDisplaySettings = .defaultSettings) -> Bool {
        bank.isTelemetryBacked && bank.hasDisplayActivity(settings: settings)
    }
}

public struct VUMeterSettingDescriptor: Equatable {
    public let title: String
    public let suffix: String
    public let range: ClosedRange<Double>
    public let defaultValue: Double
}

public struct VUMeterSettingsTrayModel: Equatable {
    public static let title = "VU Options"
    public static let startsExpanded = false
    public static let explanatoryCopy: [String] = []
    public static let settingDescriptors: [VUMeterSettingDescriptor] = [
        VUMeterSettingDescriptor(
            title: "0 VU Reference",
            suffix: " dBFS",
            range: VUMeterDisplaySettings.referenceRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.referenceDbFS
        ),
        VUMeterSettingDescriptor(
            title: "Meter Floor",
            suffix: " dBFS",
            range: VUMeterDisplaySettings.meterMinimumRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.meterMinimumDbFS
        ),
        VUMeterSettingDescriptor(
            title: "Monitor Trim",
            suffix: " dB",
            range: VUMeterDisplaySettings.trimRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.monitorTrimDb
        ),
        VUMeterSettingDescriptor(
            title: "Sonic Sphere Trim",
            suffix: " dB",
            range: VUMeterDisplaySettings.trimRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.sonicSphereTrimDb
        ),
        VUMeterSettingDescriptor(
            title: "Channel Label Gap",
            suffix: "",
            range: VUMeterDisplaySettings.offsetRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.labelGapOffset
        ),
        VUMeterSettingDescriptor(
            title: "VU Element Size",
            suffix: "",
            range: VUMeterDisplaySettings.offsetRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.elementScaleOffset
        ),
        VUMeterSettingDescriptor(
            title: "VU Size Ratio",
            suffix: "",
            range: VUMeterDisplaySettings.offsetRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.maxSizeRatioOffset
        ),
        VUMeterSettingDescriptor(
            title: "VU Outline Weight",
            suffix: "",
            range: VUMeterDisplaySettings.offsetRange,
            defaultValue: VUMeterDisplaySettings.defaultSettings.outlineWeightOffset
        )
    ]

    public let isExpanded: Bool
    public let settings: VUMeterDisplaySettings

    public init(isExpanded: Bool = Self.startsExpanded, settings: VUMeterDisplaySettings = .defaultSettings) {
        self.isExpanded = isExpanded
        self.settings = settings.clamped()
    }

    public var headerTitle: String {
        Self.title
    }

    public var headerAccessoryText: String? {
        nil
    }
}
