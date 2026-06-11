import Foundation

public enum VLCMappedInputLayout {
    public static let displayChannelCount = 9
}

public enum VUMeterDisplayMetrics {
    public static let maxBarWidth: Double = 24
    public static let minBarWidth: Double = 2
    public static let gapRatio: Double = 0.22

    public static func barWidth(containerWidth: Double, channelCount: Int) -> Double {
        let channelCount = max(channelCount, 1)
        let rawWidth = containerWidth / (Double(channelCount) + gapRatio * Double(max(channelCount - 1, 0)))
        return max(minBarWidth, min(maxBarWidth, rawWidth))
    }

    public static func totalWidth(containerWidth: Double, channelCount: Int) -> Double {
        let channelCount = max(channelCount, 1)
        let width = barWidth(containerWidth: containerWidth, channelCount: channelCount)
        return Double(channelCount) * width + Double(max(channelCount - 1, 0)) * width * gapRatio
    }
}

public enum VUMeterSignalRole: Equatable {
    case input
    case monitor
    case sonicSphere
}

public enum VUMeterResponseMode: String, CaseIterable, Identifiable, Equatable {
    case smooth = "Smooth"
    case standard = "Standard"
    case fast = "Fast"

    public var id: String { rawValue }

    func shapedActivity(_ activity: Double) -> Double {
        let clampedActivity = Self.clamp(activity, lowerBound: 0, upperBound: 1)
        switch self {
        case .smooth:
            return pow(clampedActivity, 1.18)
        case .standard:
            return clampedActivity
        case .fast:
            return pow(clampedActivity, 0.82)
        }
    }

    private static func clamp(_ value: Double, lowerBound: Double, upperBound: Double) -> Double {
        min(upperBound, max(lowerBound, value))
    }
}

public struct VUMeterDisplaySettings: Equatable {
    public static let defaultSettings = VUMeterDisplaySettings()

    public static let referenceRange = (-36.0)...(-6.0)
    public static let meterMinimumRange = (-90.0)...(-24.0)
    public static let trimRange = (-12.0)...(12.0)
    public static let offsetRange = (-10.0)...(10.0)

    public static let elementScaleCenter = 6.733140080428954
    public static let maxSizeRatioCenter = 14.66689430312875
    public static let outlineWeightCenter = 1.339100201072386
    public static let labelGapCenter = 1.0

    public let referenceDbFS: Double
    public let meterMinimumDbFS: Double
    public let responseMode: VUMeterResponseMode
    public let monitorTrimDb: Double
    public let sonicSphereTrimDb: Double
    public let elementScaleOffset: Double
    public let maxSizeRatioOffset: Double
    public let outlineWeightOffset: Double
    public let labelGapOffset: Double

    public init(
        referenceDbFS: Double = -18,
        meterMinimumDbFS: Double = -60,
        responseMode: VUMeterResponseMode = .standard,
        monitorTrimDb: Double = 0,
        sonicSphereTrimDb: Double = 0,
        elementScaleOffset: Double = 0,
        maxSizeRatioOffset: Double = 0,
        outlineWeightOffset: Double = 0,
        labelGapOffset: Double = 0
    ) {
        self.referenceDbFS = referenceDbFS
        self.meterMinimumDbFS = meterMinimumDbFS
        self.responseMode = responseMode
        self.monitorTrimDb = monitorTrimDb
        self.sonicSphereTrimDb = sonicSphereTrimDb
        self.elementScaleOffset = elementScaleOffset
        self.maxSizeRatioOffset = maxSizeRatioOffset
        self.outlineWeightOffset = outlineWeightOffset
        self.labelGapOffset = labelGapOffset
    }

    public var resolvedElementScale: Double {
        Self.clamp(Self.elementScaleCenter + clampedOffset(elementScaleOffset) * 0.18, lowerBound: 0.6, upperBound: 9.0)
    }

    public var resolvedMaxSizeRatio: Double {
        Self.clamp(Self.maxSizeRatioCenter + clampedOffset(maxSizeRatioOffset) * 0.42, lowerBound: 1.0, upperBound: 20.0)
    }

    public var resolvedOutlineWeight: Double {
        Self.clamp(Self.outlineWeightCenter + clampedOffset(outlineWeightOffset) * 0.06, lowerBound: 0.5, upperBound: 3.0)
    }

    public var resolvedLabelGapScale: Double {
        Self.clamp(Self.labelGapCenter + clampedOffset(labelGapOffset) * 0.035, lowerBound: 0.45, upperBound: 1.35)
    }

    public func clamped() -> VUMeterDisplaySettings {
        VUMeterDisplaySettings(
            referenceDbFS: Self.clamp(referenceDbFS, range: Self.referenceRange),
            meterMinimumDbFS: Self.clamp(meterMinimumDbFS, range: Self.meterMinimumRange),
            responseMode: responseMode,
            monitorTrimDb: Self.clamp(monitorTrimDb, range: Self.trimRange),
            sonicSphereTrimDb: Self.clamp(sonicSphereTrimDb, range: Self.trimRange),
            elementScaleOffset: Self.clamp(elementScaleOffset, range: Self.offsetRange),
            maxSizeRatioOffset: Self.clamp(maxSizeRatioOffset, range: Self.offsetRange),
            outlineWeightOffset: Self.clamp(outlineWeightOffset, range: Self.offsetRange),
            labelGapOffset: Self.clamp(labelGapOffset, range: Self.offsetRange)
        )
    }

    public var ballisticsConfiguration: VUMeterBallisticsConfiguration {
        let clampedSettings = clamped()
        return VUMeterBallisticsConfiguration(
            minDb: clampedSettings.meterMinimumDbFS,
            maxDb: 0
        )
    }

    public func trimDb(for role: VUMeterSignalRole) -> Double {
        switch role {
        case .input:
            return 0
        case .monitor:
            return clamped().monitorTrimDb
        case .sonicSphere:
            return clamped().sonicSphereTrimDb
        }
    }

    public func displayActivity(for level: TelemetryLevel, role: VUMeterSignalRole) -> Double {
        let clampedSettings = clamped()
        let sourceLinear = max(level.peakSinceLastReadLinear, level.smoothedRMSLinear)
        guard sourceLinear.isFinite, sourceLinear > 0 else {
            return 0
        }

        let referenceLinear = pow(10, clampedSettings.referenceDbFS / 20)
        let trimLinear = pow(10, clampedSettings.trimDb(for: role) / 20)
        let normalized = sourceLinear * trimLinear / max(referenceLinear * 4, 0.000001)
        return clampedSettings.responseMode.shapedActivity(normalized)
    }

    public func displayLevel(for level: TelemetryLevel, role: VUMeterSignalRole) -> TelemetryLevel {
        let activity = displayActivity(for: level, role: role)
        return TelemetryLevel(
            samplePeakLinear: activity,
            rmsLinear: activity,
            sampleCount: level.sampleCount,
            finiteCount: level.finiteCount,
            clipCount: level.clipCount,
            nonfiniteCount: level.nonfiniteCount
        )
    }

    private func clampedOffset(_ offset: Double) -> Double {
        Self.clamp(offset, range: Self.offsetRange)
    }

    private static func clamp(_ value: Double, range: ClosedRange<Double>) -> Double {
        clamp(value, lowerBound: range.lowerBound, upperBound: range.upperBound)
    }

    private static func clamp(_ value: Double, lowerBound: Double, upperBound: Double) -> Double {
        min(upperBound, max(lowerBound, value))
    }
}

public enum VUMeterChannelLabels {
    private static let inputLabels = [
        "L", "R", "Ls", "Rs", "Lb", "Rb", "Cb", "C", "LFE"
    ]

    public static func input(index: Int) -> String {
        guard index >= 0 else {
            return "1"
        }
        return index < inputLabels.count ? inputLabels[index] : "\(index + 1)"
    }

    public static func monitor(index: Int) -> String {
        switch index {
        case 0:
            return "L"
        case 1:
            return "R"
        default:
            return "\(index + 1)"
        }
    }

    public static func sonicSphere(index: Int) -> String {
        index == 30 ? "LFE" : "\(index + 1)"
    }
}

public struct TelemetryLevel: Equatable {
    public let samplePeakLinear: Double
    public let rmsLinear: Double
    public let sampleCount: UInt64
    public let finiteCount: UInt64
    public let clipCount: UInt64
    public let nonfiniteCount: UInt64

    public init(
        samplePeakLinear: Double = 0,
        rmsLinear: Double = 0,
        sampleCount: UInt64 = 0,
        finiteCount: UInt64 = 0,
        clipCount: UInt64 = 0,
        nonfiniteCount: UInt64 = 0
    ) {
        self.samplePeakLinear = samplePeakLinear
        self.rmsLinear = rmsLinear
        self.sampleCount = sampleCount
        self.finiteCount = finiteCount
        self.clipCount = clipCount
        self.nonfiniteCount = nonfiniteCount
    }

    public var peakSinceLastReadLinear: Double {
        sanitizedLinear(samplePeakLinear)
    }

    public var smoothedRMSLinear: Double {
        sanitizedLinear(rmsLinear)
    }

    public var clippedSinceLastRead: Bool {
        clipCount > 0
    }

    public var hasMeterSignal: Bool {
        peakSinceLastReadLinear > 0 || smoothedRMSLinear > 0 || clippedSinceLastRead
    }

    public var displayActivity: Double {
        min(1, max(peakSinceLastReadLinear, smoothedRMSLinear))
    }

    private func sanitizedLinear(_ value: Double) -> Double {
        guard value.isFinite, value > 0 else {
            return 0
        }
        return value
    }
}

public struct MeterBankSummary: Equatable {
    public let channelCount: Int
    public let activeCount: Int
    public let hotCount: Int
    public let energyPercent: Int

    public static func make(
        levels: [TelemetryLevel],
        expectedCount: Int,
        activeThreshold: Double = 0.005,
        hotThreshold: Double = 0.72
    ) -> MeterBankSummary {
        let channelCount = min(max(expectedCount, levels.count), 32)
        let visibleLevels = levels.prefix(channelCount)
        let activities = visibleLevels.map(\.displayActivity)
        let active = activities.filter { $0 >= activeThreshold }
        let energy = active.isEmpty
            ? 0
            : sqrt(active.reduce(0) { $0 + $1 * $1 } / Double(active.count))
        return MeterBankSummary(
            channelCount: channelCount,
            activeCount: active.count,
            hotCount: activities.filter { $0 >= hotThreshold }.count,
            energyPercent: Int((energy * 100).rounded())
        )
    }
}

public struct TelemetrySnapshot: Equatable {
    public let status: ProviderState
    public let sequence: UInt64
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
    public let renderedFrames: UInt64
    public let timingReportCount: UInt64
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
    public let backendHandoffAvailableFrames: UInt32
    public let backendDeviceOutputChannels: UInt32
    public let backendDeviceOutputBufferCount: UInt32
    public let backendDeviceMaxChannelsPerBuffer: UInt32
    public let backendConfiguredChannelStart: UInt32
    public let backendConfiguredChannelCount: UInt32
    public let backendDeviceNominalSampleRate: Double
    public let backendDeviceSampleRateMatch: Bool
    public let backendDeviceFormatFactsReady: Bool
    public let backendSelectedDeviceUID: String
    public let backendNameSnapshot: String
    public let backendActualDeviceName: String
    public let backendHandoffWriteCount: UInt64
    public let backendHandoffReadCount: UInt64
    public let backendHandoffOverrunFrames: UInt64
    public let backendHandoffUnderrunFrames: UInt64
    public let backendCallbackCount: UInt64
    public let backendAcceptedFrames: UInt64
    public let backendRejectedFrames: UInt64
    public let monitorBackendDiagnosticsAvailable: Bool
    public let monitorBackendPhysicalOutputEnabled: Bool
    public let monitorBackendPrepared: Bool
    public let monitorBackendStreamOpen: Bool
    public let monitorBackendPhysicalProof: Bool
    public let monitorBackendHandoffReady: Bool
    public let monitorBackendCallbackReady: Bool
    public let monitorBackendHandoffCapacityFrames: UInt32
    public let monitorBackendHandoffAvailableFrames: UInt32
    public let monitorBackendDeviceOutputChannels: UInt32
    public let monitorBackendDeviceOutputBufferCount: UInt32
    public let monitorBackendDeviceMaxChannelsPerBuffer: UInt32
    public let monitorBackendConfiguredChannelStart: UInt32
    public let monitorBackendConfiguredChannelCount: UInt32
    public let monitorBackendDeviceNominalSampleRate: Double
    public let monitorBackendDeviceSampleRateMatch: Bool
    public let monitorBackendDeviceFormatFactsReady: Bool
    public let monitorBackendSelectedDeviceUID: String
    public let monitorBackendNameSnapshot: String
    public let monitorBackendActualDeviceName: String
    public let monitorBackendHandoffWriteCount: UInt64
    public let monitorBackendHandoffReadCount: UInt64
    public let monitorBackendHandoffOverrunFrames: UInt64
    public let monitorBackendHandoffUnderrunFrames: UInt64
    public let monitorBackendCallbackCount: UInt64
    public let monitorBackendAcceptedFrames: UInt64
    public let monitorBackendRejectedFrames: UInt64
    public let monitorBackendState: String
    public let monitorBackendMessage: String
    public let errorMessage: String
    public let readError: String
    public let inputLevels: [TelemetryLevel]
    public let outputLevels: [TelemetryLevel]
    public let monitorLevels: [TelemetryLevel]
    public let heartbeatUnixMS: UInt64
    public let lastReadUnixMS: UInt64

    public init(
        status: ProviderState = .noProvider,
        sequence: UInt64 = 0,
        providerID: String = "",
        writerPID: UInt32 = 0,
        schemaVersion: UInt32 = 0,
        rendererID: String = "",
        backendName: String = "",
        inputLayoutName: String = "",
        sampleRate: UInt32 = 0,
        inputChannelCount: UInt32 = 0,
        outputChannelCount: UInt32 = 0,
        productionRouteState: String = "",
        productionDeviceName: String = "",
        productionChannelStart: UInt32 = 0,
        productionChannelCount: UInt32 = 0,
        monitorRouteState: String = "",
        monitorDeviceName: String = "",
        monitorChannelStart: UInt32 = 0,
        monitorChannelCount: UInt32 = 0,
        monitorDownmixPolicy: String = "",
        streamGeneration: UInt64 = 0,
        renderedFrames: UInt64 = 0,
        timingReportCount: UInt64 = 0,
        underrunCount: UInt64 = 0,
        overrunCount: UInt64 = 0,
        fileRingOverrunCount: UInt64 = 0,
        levelStatsDropCount: UInt64 = 0,
        backendDiagnosticsAvailable: Bool = false,
        backendDryRun: Bool = false,
        backendPhysicalProof: Bool = false,
        backendStreamOpen: Bool = false,
        backendHandoffReady: Bool = false,
        backendCallbackReady: Bool = false,
        backendHandoffCapacityFrames: UInt32 = 0,
        backendHandoffAvailableFrames: UInt32 = 0,
        backendDeviceOutputChannels: UInt32 = 0,
        backendDeviceOutputBufferCount: UInt32 = 0,
        backendDeviceMaxChannelsPerBuffer: UInt32 = 0,
        backendConfiguredChannelStart: UInt32 = 0,
        backendConfiguredChannelCount: UInt32 = 0,
        backendDeviceNominalSampleRate: Double = 0,
        backendDeviceSampleRateMatch: Bool = false,
        backendDeviceFormatFactsReady: Bool = false,
        backendSelectedDeviceUID: String = "",
        backendNameSnapshot: String = "",
        backendActualDeviceName: String = "",
        backendHandoffWriteCount: UInt64 = 0,
        backendHandoffReadCount: UInt64 = 0,
        backendHandoffOverrunFrames: UInt64 = 0,
        backendHandoffUnderrunFrames: UInt64 = 0,
        backendCallbackCount: UInt64 = 0,
        backendAcceptedFrames: UInt64 = 0,
        backendRejectedFrames: UInt64 = 0,
        monitorBackendDiagnosticsAvailable: Bool = false,
        monitorBackendPhysicalOutputEnabled: Bool = false,
        monitorBackendPrepared: Bool = false,
        monitorBackendStreamOpen: Bool = false,
        monitorBackendPhysicalProof: Bool = false,
        monitorBackendHandoffReady: Bool = false,
        monitorBackendCallbackReady: Bool = false,
        monitorBackendHandoffCapacityFrames: UInt32 = 0,
        monitorBackendHandoffAvailableFrames: UInt32 = 0,
        monitorBackendDeviceOutputChannels: UInt32 = 0,
        monitorBackendDeviceOutputBufferCount: UInt32 = 0,
        monitorBackendDeviceMaxChannelsPerBuffer: UInt32 = 0,
        monitorBackendConfiguredChannelStart: UInt32 = 0,
        monitorBackendConfiguredChannelCount: UInt32 = 0,
        monitorBackendDeviceNominalSampleRate: Double = 0,
        monitorBackendDeviceSampleRateMatch: Bool = false,
        monitorBackendDeviceFormatFactsReady: Bool = false,
        monitorBackendSelectedDeviceUID: String = "",
        monitorBackendNameSnapshot: String = "",
        monitorBackendActualDeviceName: String = "",
        monitorBackendHandoffWriteCount: UInt64 = 0,
        monitorBackendHandoffReadCount: UInt64 = 0,
        monitorBackendHandoffOverrunFrames: UInt64 = 0,
        monitorBackendHandoffUnderrunFrames: UInt64 = 0,
        monitorBackendCallbackCount: UInt64 = 0,
        monitorBackendAcceptedFrames: UInt64 = 0,
        monitorBackendRejectedFrames: UInt64 = 0,
        monitorBackendState: String = "",
        monitorBackendMessage: String = "",
        errorMessage: String = "",
        readError: String = "",
        inputLevels: [TelemetryLevel] = [],
        outputLevels: [TelemetryLevel] = [],
        monitorLevels: [TelemetryLevel] = [],
        heartbeatUnixMS: UInt64 = 0,
        lastReadUnixMS: UInt64 = 0
    ) {
        self.status = status
        self.sequence = sequence
        self.providerID = providerID
        self.writerPID = writerPID
        self.schemaVersion = schemaVersion
        self.rendererID = rendererID
        self.backendName = backendName
        self.inputLayoutName = inputLayoutName
        self.sampleRate = sampleRate
        self.inputChannelCount = inputChannelCount
        self.outputChannelCount = outputChannelCount
        self.productionRouteState = productionRouteState
        self.productionDeviceName = productionDeviceName
        self.productionChannelStart = productionChannelStart
        self.productionChannelCount = productionChannelCount
        self.monitorRouteState = monitorRouteState
        self.monitorDeviceName = monitorDeviceName
        self.monitorChannelStart = monitorChannelStart
        self.monitorChannelCount = monitorChannelCount
        self.monitorDownmixPolicy = monitorDownmixPolicy
        self.streamGeneration = streamGeneration
        self.renderedFrames = renderedFrames
        self.timingReportCount = timingReportCount
        self.underrunCount = underrunCount
        self.overrunCount = overrunCount
        self.fileRingOverrunCount = fileRingOverrunCount
        self.levelStatsDropCount = levelStatsDropCount
        self.backendDiagnosticsAvailable = backendDiagnosticsAvailable
        self.backendDryRun = backendDryRun
        self.backendPhysicalProof = backendPhysicalProof
        self.backendStreamOpen = backendStreamOpen
        self.backendHandoffReady = backendHandoffReady
        self.backendCallbackReady = backendCallbackReady
        self.backendHandoffCapacityFrames = backendHandoffCapacityFrames
        self.backendHandoffAvailableFrames = backendHandoffAvailableFrames
        self.backendDeviceOutputChannels = backendDeviceOutputChannels
        self.backendDeviceOutputBufferCount = backendDeviceOutputBufferCount
        self.backendDeviceMaxChannelsPerBuffer = backendDeviceMaxChannelsPerBuffer
        self.backendConfiguredChannelStart = backendConfiguredChannelStart
        self.backendConfiguredChannelCount = backendConfiguredChannelCount
        self.backendDeviceNominalSampleRate = backendDeviceNominalSampleRate
        self.backendDeviceSampleRateMatch = backendDeviceSampleRateMatch
        self.backendDeviceFormatFactsReady = backendDeviceFormatFactsReady
        self.backendSelectedDeviceUID = backendSelectedDeviceUID
        self.backendNameSnapshot = backendNameSnapshot
        self.backendActualDeviceName = backendActualDeviceName
        self.backendHandoffWriteCount = backendHandoffWriteCount
        self.backendHandoffReadCount = backendHandoffReadCount
        self.backendHandoffOverrunFrames = backendHandoffOverrunFrames
        self.backendHandoffUnderrunFrames = backendHandoffUnderrunFrames
        self.backendCallbackCount = backendCallbackCount
        self.backendAcceptedFrames = backendAcceptedFrames
        self.backendRejectedFrames = backendRejectedFrames
        self.monitorBackendDiagnosticsAvailable = monitorBackendDiagnosticsAvailable
        self.monitorBackendPhysicalOutputEnabled = monitorBackendPhysicalOutputEnabled
        self.monitorBackendPrepared = monitorBackendPrepared
        self.monitorBackendStreamOpen = monitorBackendStreamOpen
        self.monitorBackendPhysicalProof = monitorBackendPhysicalProof
        self.monitorBackendHandoffReady = monitorBackendHandoffReady
        self.monitorBackendCallbackReady = monitorBackendCallbackReady
        self.monitorBackendHandoffCapacityFrames = monitorBackendHandoffCapacityFrames
        self.monitorBackendHandoffAvailableFrames = monitorBackendHandoffAvailableFrames
        self.monitorBackendDeviceOutputChannels = monitorBackendDeviceOutputChannels
        self.monitorBackendDeviceOutputBufferCount = monitorBackendDeviceOutputBufferCount
        self.monitorBackendDeviceMaxChannelsPerBuffer = monitorBackendDeviceMaxChannelsPerBuffer
        self.monitorBackendConfiguredChannelStart = monitorBackendConfiguredChannelStart
        self.monitorBackendConfiguredChannelCount = monitorBackendConfiguredChannelCount
        self.monitorBackendDeviceNominalSampleRate = monitorBackendDeviceNominalSampleRate
        self.monitorBackendDeviceSampleRateMatch = monitorBackendDeviceSampleRateMatch
        self.monitorBackendDeviceFormatFactsReady = monitorBackendDeviceFormatFactsReady
        self.monitorBackendSelectedDeviceUID = monitorBackendSelectedDeviceUID
        self.monitorBackendNameSnapshot = monitorBackendNameSnapshot
        self.monitorBackendActualDeviceName = monitorBackendActualDeviceName
        self.monitorBackendHandoffWriteCount = monitorBackendHandoffWriteCount
        self.monitorBackendHandoffReadCount = monitorBackendHandoffReadCount
        self.monitorBackendHandoffOverrunFrames = monitorBackendHandoffOverrunFrames
        self.monitorBackendHandoffUnderrunFrames = monitorBackendHandoffUnderrunFrames
        self.monitorBackendCallbackCount = monitorBackendCallbackCount
        self.monitorBackendAcceptedFrames = monitorBackendAcceptedFrames
        self.monitorBackendRejectedFrames = monitorBackendRejectedFrames
        self.monitorBackendState = monitorBackendState
        self.monitorBackendMessage = monitorBackendMessage
        self.errorMessage = errorMessage
        self.readError = readError
        self.inputLevels = inputLevels
        self.outputLevels = outputLevels
        self.monitorLevels = monitorLevels
        self.heartbeatUnixMS = heartbeatUnixMS
        self.lastReadUnixMS = lastReadUnixMS
    }

    public var rendererMode: RendererMode {
        RendererMode(rendererID: rendererID)
    }

    public var heartbeatAgeMS: UInt64? {
        guard heartbeatUnixMS > 0, lastReadUnixMS > 0 else {
            return nil
        }
        return lastReadUnixMS >= heartbeatUnixMS ? lastReadUnixMS - heartbeatUnixMS : 0
    }

    public var isActiveTransport: Bool {
        status == .active && renderedFrames > 0 && sequence > 0
    }

    public var displayError: String {
        if !errorMessage.isEmpty {
            return errorMessage
        }
        return readError
    }

    public var inputMeterSummary: MeterBankSummary {
        MeterBankSummary.make(levels: inputLevels, expectedCount: Int(inputChannelCount))
    }

    public var outputMeterSummary: MeterBankSummary {
        MeterBankSummary.make(levels: outputLevels, expectedCount: Int(outputChannelCount))
    }

    public var monitorMeterSummary: MeterBankSummary {
        MeterBankSummary.make(levels: monitorLevels, expectedCount: Int(monitorChannelCount))
    }
}
