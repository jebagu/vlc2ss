import XCTest
@testable import VLC2SSGUICore

final class VUMeterDataModelTests: XCTestCase {
    func testInactiveTelemetryDoesNotShowPlaceholderMeterActivity() {
        let hot = TelemetryLevel(samplePeakLinear: 0.9, rmsLinear: 0.7, sampleCount: 128)
        let snapshot = TelemetrySnapshot(
            status: .stale,
            inputLevels: [hot],
            outputLevels: Array(repeating: hot, count: 31),
            monitorLevels: [hot, hot]
        )

        let model = VUMeterDataModel(snapshot: snapshot)

        XCTAssertFalse(model.input.isTelemetryBacked)
        XCTAssertFalse(model.monitor.isTelemetryBacked)
        XCTAssertFalse(model.sonicSphere.isTelemetryBacked)
        XCTAssertFalse(model.input.hasDisplayActivity())
        XCTAssertFalse(model.monitor.hasDisplayActivity())
        XCTAssertFalse(model.sonicSphere.hasDisplayActivity())
        XCTAssertTrue(model.monitor.paddedRawLevels.allSatisfy { $0 == TelemetryLevel() })
    }

    func testActiveTelemetryIsTheOnlyVisibleMeterSource() {
        let input = TelemetryLevel(samplePeakLinear: 0.3, rmsLinear: 0.2, sampleCount: 64)
        let output = TelemetryLevel(samplePeakLinear: 0.8, rmsLinear: 0.6, sampleCount: 64)
        let monitorLeft = TelemetryLevel(samplePeakLinear: 0.1, rmsLinear: 0.08, sampleCount: 64)
        let monitorRight = TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.14, sampleCount: 64)
        let snapshot = TelemetrySnapshot(
            status: .active,
            inputLevels: [input],
            outputLevels: Array(repeating: output, count: 31),
            monitorLevels: [monitorLeft, monitorRight]
        )

        let model = VUMeterDataModel(snapshot: snapshot)

        XCTAssertTrue(model.input.isTelemetryBacked)
        XCTAssertTrue(model.monitor.isTelemetryBacked)
        XCTAssertEqual(model.input.expectedCount, VUMeterDataModel.inputExpectedCount)
        XCTAssertEqual(model.monitor.expectedCount, 2)
        XCTAssertEqual(model.sonicSphere.expectedCount, 31)
        XCTAssertEqual(model.monitor.paddedRawLevels[0], monitorLeft)
        XCTAssertEqual(model.monitor.paddedRawLevels[1], monitorRight)
        XCTAssertNotEqual(model.monitor.paddedRawLevels[0], output)
        XCTAssertTrue(model.sonicSphere.hasDisplayActivity())
    }

    func testMonitorBankNeverFallsBackToProductionMeters() {
        let output = TelemetryLevel(samplePeakLinear: 0.9, rmsLinear: 0.6, sampleCount: 64)
        let snapshot = TelemetrySnapshot(
            status: .active,
            outputLevels: Array(repeating: output, count: 31),
            monitorLevels: []
        )

        let model = VUMeterDataModel(snapshot: snapshot)

        XCTAssertTrue(model.sonicSphere.hasDisplayActivity())
        XCTAssertFalse(model.monitor.hasDisplayActivity())
        XCTAssertEqual(model.monitor.paddedRawLevels, [TelemetryLevel(), TelemetryLevel()])
    }

    func testMeterPublishDecisionIgnoresHeartbeatOnlyChurn() {
        let active = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 32)],
            heartbeatUnixMS: 1_000,
            lastReadUnixMS: 1_010
        )
        let heartbeatOnly = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 32)],
            heartbeatUnixMS: 1_050,
            lastReadUnixMS: 1_060
        )
        let counterOnly = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            timingReportCount: 2,
            backendCallbackCount: 3,
            backendAcceptedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 64, finiteCount: 64)],
            heartbeatUnixMS: 1_050,
            lastReadUnixMS: 1_060
        )
        let transportStarted = TelemetrySnapshot(
            status: .active,
            sequence: 1,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 32)],
            heartbeatUnixMS: 1_050,
            lastReadUnixMS: 1_060
        )
        let changedLevel = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.3, rmsLinear: 0.2, sampleCount: 32)],
            heartbeatUnixMS: 1_050,
            lastReadUnixMS: 1_060
        )

        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: active, next: heartbeatOnly))
        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: active, next: counterOnly))
        XCTAssertTrue(MeterPublishDecision.shouldPublish(current: TelemetrySnapshot(status: .active, providerID: "provider-a"), next: transportStarted))
        XCTAssertTrue(MeterPublishDecision.shouldPublish(current: active, next: changedLevel))
    }

    func testMeterPublishDecisionPublishesFaultLevelChangesButNotLevelSampleCounts() {
        let active = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 32, finiteCount: 32)]
        )
        let sampleCountOnly = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 64, finiteCount: 64)]
        )
        let clipped = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 64, finiteCount: 64, clipCount: 1)]
        )

        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: active, next: sampleCountOnly))
        XCTAssertTrue(MeterPublishDecision.shouldPublish(current: active, next: clipped))
    }

    func testMeterPublishDecisionIgnoresTransportCountersButTracksLevelChanges() {
        let active = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            timingReportCount: 1,
            backendCallbackCount: 1,
            backendAcceptedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 32, finiteCount: 32)]
        )
        let counterOnly = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            timingReportCount: 2,
            backendCallbackCount: 2,
            backendAcceptedFrames: 960,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 64, finiteCount: 64)]
        )
        let levelChanged = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            timingReportCount: 2,
            backendCallbackCount: 2,
            backendAcceptedFrames: 960,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.25, rmsLinear: 0.1, sampleCount: 64, finiteCount: 64)]
        )

        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: active, next: counterOnly))
        XCTAssertTrue(MeterPublishDecision.shouldPublish(current: active, next: levelChanged))
    }

    func testMeterPublishDecisionUsesSanitizedMeterSemantics() {
        let active = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [
                TelemetryLevel(samplePeakLinear: -0.5, rmsLinear: .nan, sampleCount: 32, finiteCount: 32)
            ]
        )
        let sanitizedSame = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            outputLevels: [
                TelemetryLevel(samplePeakLinear: 0, rmsLinear: 0, sampleCount: 256, finiteCount: 256)
            ]
        )
        let peakChanged = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            outputLevels: [
                TelemetryLevel(samplePeakLinear: 0.01, rmsLinear: 0, sampleCount: 256, finiteCount: 256)
            ]
        )
        let clipChanged = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            outputLevels: [
                TelemetryLevel(samplePeakLinear: 0, rmsLinear: 0, sampleCount: 256, finiteCount: 256, clipCount: 1)
            ]
        )

        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: active, next: sanitizedSame))
        XCTAssertTrue(MeterPublishDecision.shouldPublish(current: active, next: peakChanged))
        XCTAssertTrue(MeterPublishDecision.shouldPublish(current: active, next: clipChanged))
    }

    func testInactiveUnchangedSnapshotsDoNotPublishForReadClockChanges() {
        let current = TelemetrySnapshot(status: .noProvider, heartbeatUnixMS: 0, lastReadUnixMS: 100)
        let next = TelemetrySnapshot(status: .noProvider, heartbeatUnixMS: 0, lastReadUnixMS: 200)

        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: current, next: next))
    }

    func testTelemetryPollPublishDecisionAlwaysPublishesActiveTransportFrames() {
        let current = TelemetrySnapshot(
            status: .active,
            sequence: 10,
            providerID: "provider-a",
            renderedFrames: 480,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 32, finiteCount: 32)]
        )
        let counterOnly = TelemetrySnapshot(
            status: .active,
            sequence: 11,
            providerID: "provider-a",
            renderedFrames: 960,
            outputLevels: [TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1, sampleCount: 64, finiteCount: 64)]
        )
        let unchangedInactive = TelemetrySnapshot(status: .noProvider, heartbeatUnixMS: 0, lastReadUnixMS: 200)

        XCTAssertFalse(MeterPublishDecision.shouldPublish(current: current, next: counterOnly))
        XCTAssertTrue(TelemetryPollPublishDecision.shouldPublish(current: current, next: counterOnly))
        XCTAssertFalse(TelemetryPollPublishDecision.shouldPublish(current: unchangedInactive, next: unchangedInactive))
    }

    func testMeterAnimationRequiresLiveTelemetryAndDisplayActivity() {
        let activeLevel = TelemetryLevel(samplePeakLinear: 0.4, rmsLinear: 0.2, sampleCount: 128)
        let activeBank = VUMeterBankData(
            id: .monitor,
            title: "Monitor",
            role: .monitor,
            expectedCount: 2,
            rawLevels: [activeLevel, TelemetryLevel()],
            labels: ["L", "R"],
            isTelemetryBacked: true
        )
        let inactiveBank = VUMeterBankData(
            id: .monitor,
            title: "Monitor",
            role: .monitor,
            expectedCount: 2,
            rawLevels: [activeLevel, TelemetryLevel()],
            labels: ["L", "R"],
            isTelemetryBacked: false
        )
        let silentBank = VUMeterBankData(
            id: .monitor,
            title: "Monitor",
            role: .monitor,
            expectedCount: 2,
            rawLevels: [TelemetryLevel(), TelemetryLevel()],
            labels: ["L", "R"],
            isTelemetryBacked: true
        )

        XCTAssertTrue(MeterPublishDecision.shouldAnimate(activeBank))
        XCTAssertFalse(MeterPublishDecision.shouldAnimate(inactiveBank))
        XCTAssertFalse(MeterPublishDecision.shouldAnimate(silentBank))
    }

    func testVUMeterEnvelopeFollowerAppliesAttackReleaseAndDbClamp() {
        let follower = VUMeterEnvelopeFollower(configuration: VUMeterBallisticsConfiguration(
            attackSeconds: 0.010,
            releaseSeconds: 0.300,
            peakHoldSeconds: 0.500,
            minDb: -60,
            maxDb: 0
        ))

        let initial = follower.update(source: TelemetryLevel(), targetLinear: 0, deltaTime: 0)
        XCTAssertEqual(initial.decibels, -60)
        XCTAssertEqual(initial.activity, 0)

        let attacking = follower.update(source: TelemetryLevel(samplePeakLinear: 1), targetLinear: 1, deltaTime: 0.005)
        XCTAssertGreaterThan(attacking.activity, 0)
        XCTAssertLessThan(attacking.activity, 1)

        let sustained = follower.update(source: TelemetryLevel(samplePeakLinear: 1), targetLinear: 1, deltaTime: 0.050)
        XCTAssertGreaterThan(sustained.activity, attacking.activity)
        XCTAssertLessThanOrEqual(sustained.decibels, 0)

        let releasing = follower.update(source: TelemetryLevel(), targetLinear: 0, deltaTime: 0.010)
        XCTAssertLessThan(releasing.activity, sustained.activity)
        XCTAssertGreaterThan(releasing.activity, 0)
    }

    func testVUMeterDisplayLevelImmediateCarriesDbStateForRenderer() {
        let source = TelemetryLevel(samplePeakLinear: 0.5, rmsLinear: 0.25, sampleCount: 128, finiteCount: 128)
        let displayLevel = VUMeterDisplayLevel.immediate(source: source, targetLinear: 0.5)

        XCTAssertEqual(displayLevel.source, source)
        XCTAssertEqual(displayLevel.decibels, displayLevel.peakHoldDecibels)
        XCTAssertEqual(displayLevel.activity, displayLevel.peakHoldActivity)
        XCTAssertFalse(displayLevel.isPeakHeld)
        XCTAssertGreaterThan(displayLevel.decibels, -7)
        XCTAssertLessThan(displayLevel.decibels, -5)
    }

    func testVUMeterDisplayLevelImmediateUsesConfiguredDbRange() {
        let source = TelemetryLevel(samplePeakLinear: 0.001, rmsLinear: 0.001, sampleCount: 128, finiteCount: 128)
        let narrowRange = VUMeterDisplayLevel.immediate(
            source: source,
            targetLinear: 0.001,
            configuration: VUMeterBallisticsConfiguration(minDb: -48, maxDb: 0)
        )
        let wideRange = VUMeterDisplayLevel.immediate(
            source: source,
            targetLinear: 0.001,
            configuration: VUMeterBallisticsConfiguration(minDb: -90, maxDb: 0)
        )

        XCTAssertEqual(narrowRange.decibels, -48)
        XCTAssertEqual(narrowRange.activity, 0)
        XCTAssertEqual(wideRange.decibels, -60, accuracy: 0.0001)
        XCTAssertGreaterThan(wideRange.activity, narrowRange.activity)
    }

    func testVUMeterEnvelopeFollowerMaintainsPeakHoldOnMessageThreadModel() {
        let follower = VUMeterEnvelopeFollower(configuration: VUMeterBallisticsConfiguration(
            attackSeconds: 0.010,
            releaseSeconds: 0.300,
            peakHoldSeconds: 0.500,
            minDb: -60,
            maxDb: 0
        ))

        _ = follower.update(source: TelemetryLevel(samplePeakLinear: 0.8), targetLinear: 0.8, deltaTime: 0)
        let held = follower.update(source: TelemetryLevel(samplePeakLinear: 0.1), targetLinear: 0.1, deltaTime: 0.100)

        XCTAssertTrue(held.isPeakHeld)
        XCTAssertGreaterThan(held.peakHoldActivity, held.activity)

        let expired = follower.update(source: TelemetryLevel(samplePeakLinear: 0.1), targetLinear: 0.1, deltaTime: 0.500)
        XCTAssertFalse(expired.isPeakHeld)
    }

    func testVUMeterBallisticsBankProducesDisplayLevelsAndRetainsReleaseActivity() {
        let bank = VUMeterBallisticsBank()
        let activeLevels = bank.displayLevels(
            rawLevels: [TelemetryLevel(samplePeakLinear: 0.7)],
            expectedCount: 2,
            role: .input,
            timestamp: 1.0
        )

        XCTAssertEqual(activeLevels.count, 2)
        XCTAssertTrue(bank.hasDisplayActivity())

        let releaseLevels = bank.displayLevels(
            rawLevels: [TelemetryLevel(), TelemetryLevel()],
            expectedCount: 2,
            role: .input,
            timestamp: 1.1
        )

        XCTAssertGreaterThan(releaseLevels[0].activity, 0)
        XCTAssertTrue(bank.hasDisplayActivity())

        bank.reset()
        XCTAssertFalse(bank.hasDisplayActivity())
    }

    func testVUMeterBallisticsBankResetsWhenDbRangeChanges() {
        let bank = VUMeterBallisticsBank()
        let rawLevels = [TelemetryLevel(samplePeakLinear: 0.1, rmsLinear: 0.05, sampleCount: 128)]
        let narrowRange = VUMeterDisplaySettings(meterMinimumDbFS: -48)
        let wideRange = VUMeterDisplaySettings(meterMinimumDbFS: -90)

        let first = bank.displayLevels(
            rawLevels: rawLevels,
            expectedCount: 1,
            settings: narrowRange,
            role: .input,
            timestamp: 1.0
        )
        let second = bank.displayLevels(
            rawLevels: rawLevels,
            expectedCount: 1,
            settings: wideRange,
            role: .input,
            timestamp: 1.1
        )

        XCTAssertGreaterThan(second[0].activity, first[0].activity)
        XCTAssertFalse(second[0].isPeakHeld)
    }

    func testTelemetryPollCadenceUsesActiveStaleAndNoProviderIntervals() {
        let cadence = TelemetryPollCadence.standard

        XCTAssertEqual(cadence.interval(for: .active), 1.0 / 30.0)
        XCTAssertEqual(cadence.interval(for: .stale), 0.5)
        XCTAssertEqual(cadence.interval(for: .noProvider), 1.0)
        XCTAssertEqual(cadence.interval(for: .invalid), 1.0)

        let custom = TelemetryPollCadence(active: 0.1, stale: 0.25, noProvider: 2.0)
        XCTAssertEqual(custom.interval(for: .active), 0.1)
        XCTAssertEqual(custom.interval(for: .stale), 0.25)
        XCTAssertEqual(custom.interval(for: .noProvider), 2.0)
    }

    func testTelemetryProviderCacheLocksOntoActiveAutoProvider() {
        var cache = TelemetryProviderCache()

        XCTAssertNil(cache.readerProvider)
        XCTAssertTrue(cache.observe(
            snapshot: TelemetrySnapshot(status: .active, providerID: "provider-a"),
            usedProvider: nil
        ))
        XCTAssertEqual(cache.readerProvider, "provider-a")
        XCTAssertTrue(cache.shouldFallbackToAutoRegistryOnFailure)

        XCTAssertFalse(cache.observe(
            snapshot: TelemetrySnapshot(status: .active, providerID: "provider-a"),
            usedProvider: "provider-a"
        ))
        XCTAssertEqual(cache.readerProvider, "provider-a")

        XCTAssertFalse(cache.observe(
            status: .active,
            providerID: "provider-a",
            usedProvider: "provider-a"
        ))
        XCTAssertEqual(cache.readerProvider, "provider-a")
    }

    func testTelemetryProviderCacheClearsFailedAutoProvider() {
        var cache = TelemetryProviderCache()

        XCTAssertTrue(cache.observe(
            snapshot: TelemetrySnapshot(status: .active, providerID: "provider-a"),
            usedProvider: nil
        ))
        XCTAssertTrue(cache.observe(
            snapshot: TelemetrySnapshot(status: .noProvider),
            usedProvider: "provider-a"
        ))

        XCTAssertNil(cache.readerProvider)
        XCTAssertFalse(cache.shouldFallbackToAutoRegistryOnFailure)
    }

    func testTelemetryProviderCacheLeavesExplicitProviderAlone() {
        var cache = TelemetryProviderCache(initialProvider: "manual-provider")

        XCTAssertEqual(cache.readerProvider, "manual-provider")
        XCTAssertFalse(cache.shouldFallbackToAutoRegistryOnFailure)
        XCTAssertFalse(cache.observe(
            snapshot: TelemetrySnapshot(status: .active, providerID: "provider-a"),
            usedProvider: "manual-provider"
        ))
        XCTAssertEqual(cache.readerProvider, "manual-provider")
    }

    func testVUMeterSettingsTrayDefaultsAreCollapsedAndOperational() {
        let tray = VUMeterSettingsTrayModel(settings: VUMeterDisplaySettings(
            referenceDbFS: -90,
            meterMinimumDbFS: -120,
            monitorTrimDb: 40,
            sonicSphereTrimDb: -40,
            elementScaleOffset: 20,
            maxSizeRatioOffset: -20,
            outlineWeightOffset: 20,
            labelGapOffset: -20
        ))

        XCTAssertFalse(tray.isExpanded)
        XCTAssertEqual(tray.headerTitle, "VU Options")
        XCTAssertNil(tray.headerAccessoryText)
        XCTAssertTrue(VUMeterSettingsTrayModel.explanatoryCopy.isEmpty)
        XCTAssertEqual(tray.settings.referenceDbFS, VUMeterDisplaySettings.referenceRange.lowerBound)
        XCTAssertEqual(tray.settings.meterMinimumDbFS, VUMeterDisplaySettings.meterMinimumRange.lowerBound)
        XCTAssertEqual(tray.settings.monitorTrimDb, VUMeterDisplaySettings.trimRange.upperBound)
        XCTAssertEqual(
            VUMeterSettingsTrayModel.settingDescriptors.map(\.title),
            [
                "0 VU Reference",
                "Meter Floor",
                "Monitor Trim",
                "Sonic Sphere Trim",
                "Channel Label Gap",
                "VU Element Size",
                "VU Size Ratio",
                "VU Outline Weight"
            ]
        )
    }
}
