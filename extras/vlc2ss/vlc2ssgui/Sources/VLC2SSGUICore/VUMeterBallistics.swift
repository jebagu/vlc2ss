import Foundation

public struct VUMeterDisplayLevel: Equatable {
    public let activity: Double
    public let peakHoldActivity: Double
    public let decibels: Double
    public let peakHoldDecibels: Double
    public let isPeakHeld: Bool
    public let source: TelemetryLevel

    public init(
        activity: Double,
        peakHoldActivity: Double,
        decibels: Double,
        peakHoldDecibels: Double,
        isPeakHeld: Bool,
        source: TelemetryLevel
    ) {
        self.activity = min(1, max(0, activity))
        self.peakHoldActivity = min(1, max(0, peakHoldActivity))
        self.decibels = decibels
        self.peakHoldDecibels = peakHoldDecibels
        self.isPeakHeld = isPeakHeld
        self.source = source
    }

    public static func immediate(
        source: TelemetryLevel,
        targetLinear: Double,
        configuration: VUMeterBallisticsConfiguration = VUMeterBallisticsConfiguration()
    ) -> VUMeterDisplayLevel {
        let scale = VUMeterDbScale(configuration: configuration)
        let db = scale.clampedDb(forLinear: targetLinear)
        let activity = scale.normalizedActivity(forDb: db)
        return VUMeterDisplayLevel(
            activity: activity,
            peakHoldActivity: activity,
            decibels: db,
            peakHoldDecibels: db,
            isPeakHeld: false,
            source: source
        )
    }

    public var telemetryLevel: TelemetryLevel {
        TelemetryLevel(
            samplePeakLinear: activity,
            rmsLinear: activity,
            sampleCount: source.sampleCount,
            finiteCount: source.finiteCount,
            clipCount: source.clipCount,
            nonfiniteCount: source.nonfiniteCount
        )
    }
}

public struct VUMeterDbScale: Equatable {
    public let minDb: Double
    public let maxDb: Double

    public init(minDb: Double = -60, maxDb: Double = 0) {
        if minDb < maxDb {
            self.minDb = minDb
            self.maxDb = maxDb
        } else {
            self.minDb = -60
            self.maxDb = 0
        }
    }

    public init(configuration: VUMeterBallisticsConfiguration) {
        self.init(minDb: configuration.minDb, maxDb: configuration.maxDb)
    }

    public func clampedDb(forLinear linear: Double) -> Double {
        let safeLinear = max(sanitizedLinear(linear), 1e-9)
        let db = 20 * log10(safeLinear)
        return min(maxDb, max(minDb, db))
    }

    public func normalizedActivity(forDb db: Double) -> Double {
        let span = max(maxDb - minDb, 0.000001)
        return min(1, max(0, (db - minDb) / span))
    }

    private func sanitizedLinear(_ value: Double) -> Double {
        guard value.isFinite, value > 0 else {
            return 0
        }
        return value
    }
}

public struct VUMeterBallisticsConfiguration: Equatable {
    public let attackSeconds: Double
    public let releaseSeconds: Double
    public let peakHoldSeconds: Double
    public let minDb: Double
    public let maxDb: Double

    public init(
        attackSeconds: Double = 0.010,
        releaseSeconds: Double = 0.300,
        peakHoldSeconds: Double = 0.500,
        minDb: Double = -60,
        maxDb: Double = 0
    ) {
        self.attackSeconds = max(0.000001, attackSeconds)
        self.releaseSeconds = max(0.000001, releaseSeconds)
        self.peakHoldSeconds = max(0, peakHoldSeconds)
        if minDb < maxDb {
            self.minDb = minDb
            self.maxDb = maxDb
        } else {
            self.minDb = -60
            self.maxDb = 0
        }
    }
}

public final class VUMeterEnvelopeFollower {
    private let configuration: VUMeterBallisticsConfiguration
    private var envelopeLinear = 0.0
    private var peakHoldLinear = 0.0
    private var peakHoldRemaining = 0.0
    private var hasReceivedSample = false

    public init(configuration: VUMeterBallisticsConfiguration = VUMeterBallisticsConfiguration()) {
        self.configuration = configuration
    }

    public func reset() {
        envelopeLinear = 0
        peakHoldLinear = 0
        peakHoldRemaining = 0
        hasReceivedSample = false
    }

    public func update(source: TelemetryLevel, targetLinear: Double, deltaTime: TimeInterval) -> VUMeterDisplayLevel {
        let target = Self.sanitizedLinear(targetLinear)
        let dt = max(0, deltaTime)

        if !hasReceivedSample {
            envelopeLinear = target
            peakHoldLinear = target
            peakHoldRemaining = target > 0 ? configuration.peakHoldSeconds : 0
            hasReceivedSample = true
        } else {
            let timeConstant = target > envelopeLinear ? configuration.attackSeconds : configuration.releaseSeconds
            envelopeLinear = Self.applyBallistics(current: envelopeLinear, target: target, deltaTime: dt, timeConstant: timeConstant)

            if target >= peakHoldLinear {
                peakHoldLinear = target
                peakHoldRemaining = target > 0 ? configuration.peakHoldSeconds : 0
            } else if peakHoldRemaining > 0 {
                peakHoldRemaining = max(0, peakHoldRemaining - dt)
            } else {
                peakHoldLinear = Self.applyBallistics(
                    current: peakHoldLinear,
                    target: target,
                    deltaTime: dt,
                    timeConstant: configuration.releaseSeconds
                )
            }
        }

        let scale = VUMeterDbScale(configuration: configuration)
        let decibels = scale.clampedDb(forLinear: envelopeLinear)
        let peakHoldDecibels = scale.clampedDb(forLinear: peakHoldLinear)
        return VUMeterDisplayLevel(
            activity: scale.normalizedActivity(forDb: decibels),
            peakHoldActivity: scale.normalizedActivity(forDb: peakHoldDecibels),
            decibels: decibels,
            peakHoldDecibels: peakHoldDecibels,
            isPeakHeld: peakHoldRemaining > 0 && peakHoldLinear > envelopeLinear,
            source: source
        )
    }

    private static func sanitizedLinear(_ value: Double) -> Double {
        guard value.isFinite, value > 0 else {
            return 0
        }
        return value
    }

    private static func applyBallistics(current: Double, target: Double, deltaTime: TimeInterval, timeConstant: Double) -> Double {
        guard deltaTime > 0 else {
            return current
        }
        let alpha = exp(-deltaTime / max(timeConstant, 0.000001))
        return target + (current - target) * alpha
    }
}

public final class VUMeterBallisticsBank {
    private var configuration: VUMeterBallisticsConfiguration
    private var followers: [VUMeterEnvelopeFollower] = []
    private var lastDisplayLevels: [VUMeterDisplayLevel] = []
    private var lastUpdateTime: TimeInterval?

    public init(configuration: VUMeterBallisticsConfiguration = VUMeterBallisticsConfiguration()) {
        self.configuration = configuration
    }

    public func reset() {
        followers.forEach { $0.reset() }
        lastDisplayLevels = []
        lastUpdateTime = nil
    }

    public func hasDisplayActivity(threshold: Double = 0.0001) -> Bool {
        lastDisplayLevels.contains { level in
            level.activity > threshold || level.peakHoldActivity > threshold || level.isPeakHeld
        }
    }

    public func displayLevels(
        rawLevels: [TelemetryLevel],
        expectedCount: Int,
        settings: VUMeterDisplaySettings = .defaultSettings,
        role: VUMeterSignalRole,
        timestamp: TimeInterval
    ) -> [VUMeterDisplayLevel] {
        applyConfiguration(settings.ballisticsConfiguration)
        let count = min(max(expectedCount, 0), 32)
        ensureFollowerCount(count)
        let dt = lastUpdateTime.map { max(0, timestamp - $0) } ?? 0
        lastUpdateTime = timestamp

        let displaySettings = settings.clamped()
        let nextLevels = (0..<count).map { index in
            let level = index < rawLevels.count ? rawLevels[index] : TelemetryLevel()
            let target = displaySettings.displayActivity(for: level, role: role)
            return followers[index].update(source: level, targetLinear: target, deltaTime: dt)
        }
        lastDisplayLevels = nextLevels
        return nextLevels
    }

    private func ensureFollowerCount(_ count: Int) {
        if followers.count > count {
            followers.removeLast(followers.count - count)
        }
        while followers.count < count {
            followers.append(VUMeterEnvelopeFollower(configuration: configuration))
        }
    }

    private func applyConfiguration(_ nextConfiguration: VUMeterBallisticsConfiguration) {
        guard configuration != nextConfiguration else {
            return
        }
        configuration = nextConfiguration
        followers = []
        lastDisplayLevels = []
        lastUpdateTime = nil
    }
}
