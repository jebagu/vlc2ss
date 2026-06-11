import Foundation
import XCTest
@testable import VLC2SSGUICore
import VLC2SSTelemetryBridge

final class TelemetrySnapshotTests: XCTestCase {
    func testProviderStateMapping() {
        XCTAssertEqual(ProviderState(rawStatus: 0), .noProvider)
        XCTAssertEqual(ProviderState(rawStatus: 1), .stale)
        XCTAssertEqual(ProviderState(rawStatus: 2), .active)
        XCTAssertEqual(ProviderState(rawStatus: 3), .invalid)
        XCTAssertEqual(ProviderState(rawStatus: 99), .noProvider)
    }

    func testRendererModeInference() {
        XCTAssertEqual(RendererMode(rendererID: "equal_mono_31"), .allMono)
        XCTAssertEqual(RendererMode(rendererID: "stereo_2_0"), .automatic)
        XCTAssertEqual(RendererMode(rendererID: ""), .automatic)
    }

    func testHeartbeatAgeCalculation() {
        let snapshot = TelemetrySnapshot(heartbeatUnixMS: 1_000, lastReadUnixMS: 1_250)
        XCTAssertEqual(snapshot.heartbeatAgeMS, 250)
    }

    func testLevelActivityClampsRawLinearValues() {
        XCTAssertEqual(TelemetryLevel(samplePeakLinear: 1.4, rmsLinear: 0.2).displayActivity, 1)
        XCTAssertEqual(TelemetryLevel(samplePeakLinear: -1, rmsLinear: 0.4).displayActivity, 0.4)
    }

    func testTelemetryLevelExposesBackendMeterSemantics() {
        let transient = TelemetryLevel(samplePeakLinear: 1.25, rmsLinear: 0.12, clipCount: 1)
        XCTAssertEqual(transient.peakSinceLastReadLinear, 1.25)
        XCTAssertEqual(transient.smoothedRMSLinear, 0.12)
        XCTAssertTrue(transient.clippedSinceLastRead)
        XCTAssertTrue(transient.hasMeterSignal)
        XCTAssertEqual(transient.displayActivity, 1.0)

        let invalid = TelemetryLevel(samplePeakLinear: -.infinity, rmsLinear: .nan)
        XCTAssertEqual(invalid.peakSinceLastReadLinear, 0)
        XCTAssertEqual(invalid.smoothedRMSLinear, 0)
        XCTAssertFalse(invalid.hasMeterSignal)
        XCTAssertEqual(invalid.displayActivity, 0)
    }

    func testMeterBankSummaryCountsHotActiveAndEnergy() {
        let levels = [
            TelemetryLevel(samplePeakLinear: 0.0, rmsLinear: 0.0),
            TelemetryLevel(samplePeakLinear: 0.25, rmsLinear: 0.1),
            TelemetryLevel(samplePeakLinear: 0.8, rmsLinear: 0.3)
        ]

        let summary = MeterBankSummary.make(levels: levels, expectedCount: 4)

        XCTAssertEqual(summary.channelCount, 4)
        XCTAssertEqual(summary.activeCount, 2)
        XCTAssertEqual(summary.hotCount, 1)
        XCTAssertEqual(summary.energyPercent, 59)
    }

    func testInputMeterSummaryHandlesEightChannelTelemetry() {
        let levels = (0..<8).map { index in
            TelemetryLevel(samplePeakLinear: index == 7 ? 0.8 : 0.2, rmsLinear: 0.1)
        }
        let snapshot = TelemetrySnapshot(inputChannelCount: 8, inputLevels: levels)

        XCTAssertEqual(snapshot.inputMeterSummary.channelCount, 8)
        XCTAssertEqual(snapshot.inputMeterSummary.activeCount, 8)
        XCTAssertEqual(snapshot.inputMeterSummary.hotCount, 1)
    }

    func testInputMeterSummaryDoesNotClampAtEightChannels() {
        let levels = (0..<32).map { _ in
            TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1)
        }
        let snapshot = TelemetrySnapshot(inputChannelCount: 32, inputLevels: levels)

        XCTAssertEqual(snapshot.inputMeterSummary.channelCount, 32)
        XCTAssertEqual(snapshot.inputMeterSummary.activeCount, 32)
        XCTAssertEqual(snapshot.inputMeterSummary.hotCount, 0)
    }

    func testMonitorMeterSummaryUsesMonitorChannelCount() {
        let levels = [
            TelemetryLevel(samplePeakLinear: 0.2, rmsLinear: 0.1),
            TelemetryLevel(samplePeakLinear: 0.9, rmsLinear: 0.2)
        ]
        let snapshot = TelemetrySnapshot(monitorChannelCount: 2, monitorLevels: levels)

        XCTAssertEqual(snapshot.monitorMeterSummary.channelCount, 2)
        XCTAssertEqual(snapshot.monitorMeterSummary.activeCount, 2)
        XCTAssertEqual(snapshot.monitorMeterSummary.hotCount, 1)
    }

    func testVLCMappedInputMeterDisplayCountUsesMappedChannelMax() {
        XCTAssertEqual(VLCMappedInputLayout.displayChannelCount, 9)
    }

    func testVUMeterChannelLabelsUseBareMonitorAndSonicSphereNames() {
        XCTAssertEqual(VUMeterChannelLabels.monitor(index: 0), "L")
        XCTAssertEqual(VUMeterChannelLabels.monitor(index: 1), "R")
        XCTAssertEqual(VUMeterChannelLabels.monitor(index: 2), "3")
        XCTAssertEqual(VUMeterChannelLabels.sonicSphere(index: 0), "1")
        XCTAssertEqual(VUMeterChannelLabels.sonicSphere(index: 29), "30")
        XCTAssertEqual(VUMeterChannelLabels.sonicSphere(index: 30), "LFE")
    }

    func testVUMeterChannelLabelsUseKnownInputSurroundNamesAndFallback() {
        XCTAssertEqual(VUMeterChannelLabels.input(index: 0), "L")
        XCTAssertEqual(VUMeterChannelLabels.input(index: 1), "R")
        XCTAssertEqual(VUMeterChannelLabels.input(index: 2), "Ls")
        XCTAssertEqual(VUMeterChannelLabels.input(index: 7), "C")
        XCTAssertEqual(VUMeterChannelLabels.input(index: 8), "LFE")
        XCTAssertEqual(VUMeterChannelLabels.input(index: 9), "10")
    }

    func testBackendDiagnosticsFieldsDefaultAndRoundTrip() {
        let empty = TelemetrySnapshot()
        XCTAssertFalse(empty.backendDiagnosticsAvailable)
        XCTAssertEqual(empty.backendHandoffWriteCount, 0)

        let snapshot = TelemetrySnapshot(
            backendDiagnosticsAvailable: true,
            backendDryRun: true,
            backendPhysicalProof: false,
            backendStreamOpen: false,
            backendHandoffReady: true,
            backendCallbackReady: true,
            backendHandoffCapacityFrames: 256,
            backendHandoffAvailableFrames: 4,
            backendHandoffWriteCount: 2,
            backendHandoffReadCount: 1,
            backendHandoffOverrunFrames: 3,
            backendHandoffUnderrunFrames: 5,
            backendCallbackCount: 7,
            backendAcceptedFrames: 11,
            backendRejectedFrames: 13
        )

        XCTAssertTrue(snapshot.backendDiagnosticsAvailable)
        XCTAssertTrue(snapshot.backendDryRun)
        XCTAssertFalse(snapshot.backendPhysicalProof)
        XCTAssertFalse(snapshot.backendStreamOpen)
        XCTAssertTrue(snapshot.backendHandoffReady)
        XCTAssertTrue(snapshot.backendCallbackReady)
        XCTAssertEqual(snapshot.backendHandoffCapacityFrames, 256)
        XCTAssertEqual(snapshot.backendHandoffAvailableFrames, 4)
        XCTAssertEqual(snapshot.backendHandoffWriteCount, 2)
        XCTAssertEqual(snapshot.backendHandoffReadCount, 1)
        XCTAssertEqual(snapshot.backendHandoffOverrunFrames, 3)
        XCTAssertEqual(snapshot.backendHandoffUnderrunFrames, 5)
        XCTAssertEqual(snapshot.backendCallbackCount, 7)
        XCTAssertEqual(snapshot.backendAcceptedFrames, 11)
        XCTAssertEqual(snapshot.backendRejectedFrames, 13)
    }

    func testMonitorBackendDiagnosticsFieldsDefaultAndRoundTrip() {
        let empty = TelemetrySnapshot()
        XCTAssertFalse(empty.monitorBackendDiagnosticsAvailable)
        XCTAssertFalse(empty.monitorBackendStreamOpen)
        XCTAssertEqual(empty.monitorBackendHandoffWriteCount, 0)

        let snapshot = TelemetrySnapshot(
            monitorBackendDiagnosticsAvailable: true,
            monitorBackendPhysicalOutputEnabled: true,
            monitorBackendPrepared: true,
            monitorBackendStreamOpen: true,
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
            monitorBackendNameSnapshot: "Studio Display Speakers",
            monitorBackendActualDeviceName: "Studio Display Speakers",
            monitorBackendHandoffWriteCount: 21,
            monitorBackendHandoffReadCount: 20,
            monitorBackendHandoffOverrunFrames: 1,
            monitorBackendHandoffUnderrunFrames: 2,
            monitorBackendCallbackCount: 30,
            monitorBackendAcceptedFrames: 1024,
            monitorBackendRejectedFrames: 3,
            monitorBackendState: "active",
            monitorBackendMessage: "monitor_coreaudio_stream_started"
        )

        XCTAssertTrue(snapshot.monitorBackendDiagnosticsAvailable)
        XCTAssertTrue(snapshot.monitorBackendPhysicalOutputEnabled)
        XCTAssertTrue(snapshot.monitorBackendPrepared)
        XCTAssertTrue(snapshot.monitorBackendStreamOpen)
        XCTAssertFalse(snapshot.monitorBackendPhysicalProof)
        XCTAssertTrue(snapshot.monitorBackendHandoffReady)
        XCTAssertTrue(snapshot.monitorBackendCallbackReady)
        XCTAssertEqual(snapshot.monitorBackendHandoffCapacityFrames, 512)
        XCTAssertEqual(snapshot.monitorBackendHandoffAvailableFrames, 8)
        XCTAssertEqual(snapshot.monitorBackendDeviceOutputChannels, 8)
        XCTAssertEqual(snapshot.monitorBackendConfiguredChannelCount, 2)
        XCTAssertEqual(snapshot.monitorBackendSelectedDeviceUID, "monitor-device-a")
        XCTAssertEqual(snapshot.monitorBackendHandoffWriteCount, 21)
        XCTAssertEqual(snapshot.monitorBackendHandoffUnderrunFrames, 2)
        XCTAssertEqual(snapshot.monitorBackendCallbackCount, 30)
        XCTAssertEqual(snapshot.monitorBackendAcceptedFrames, 1024)
        XCTAssertEqual(snapshot.monitorBackendRejectedFrames, 3)
        XCTAssertEqual(snapshot.monitorBackendState, "active")
        XCTAssertEqual(snapshot.monitorBackendMessage, "monitor_coreaudio_stream_started")
    }

    func testMeterDisplayMetricsClampLowChannelBarWidth() {
        let inputWidth = VUMeterDisplayMetrics.barWidth(containerWidth: 1_600, channelCount: 9)
        let outputWidth = VUMeterDisplayMetrics.barWidth(containerWidth: 1_600, channelCount: 31)

        XCTAssertEqual(inputWidth, VUMeterDisplayMetrics.maxBarWidth)
        XCTAssertEqual(outputWidth, VUMeterDisplayMetrics.maxBarWidth)
        XCTAssertLessThan(VUMeterDisplayMetrics.totalWidth(containerWidth: 1_600, channelCount: 9), 1_600)
    }

    func testVUMeterDisplaySettingsClampDefaultsAndOffsets() {
        let defaults = VUMeterDisplaySettings.defaultSettings
        XCTAssertEqual(defaults.referenceDbFS, -18)
        XCTAssertEqual(defaults.meterMinimumDbFS, -60)
        XCTAssertEqual(defaults.responseMode, .standard)
        XCTAssertEqual(defaults.monitorTrimDb, 0)
        XCTAssertEqual(defaults.sonicSphereTrimDb, 0)

        let settings = VUMeterDisplaySettings(
            referenceDbFS: -90,
            meterMinimumDbFS: -120,
            monitorTrimDb: 40,
            sonicSphereTrimDb: -40,
            elementScaleOffset: 22,
            maxSizeRatioOffset: -22,
            outlineWeightOffset: 22,
            labelGapOffset: -22
        )
        .clamped()

        XCTAssertEqual(settings.referenceDbFS, VUMeterDisplaySettings.referenceRange.lowerBound)
        XCTAssertEqual(settings.meterMinimumDbFS, VUMeterDisplaySettings.meterMinimumRange.lowerBound)
        XCTAssertEqual(settings.monitorTrimDb, VUMeterDisplaySettings.trimRange.upperBound)
        XCTAssertEqual(settings.sonicSphereTrimDb, VUMeterDisplaySettings.trimRange.lowerBound)
        XCTAssertEqual(settings.elementScaleOffset, VUMeterDisplaySettings.offsetRange.upperBound)
        XCTAssertEqual(settings.maxSizeRatioOffset, VUMeterDisplaySettings.offsetRange.lowerBound)
        XCTAssertEqual(settings.outlineWeightOffset, VUMeterDisplaySettings.offsetRange.upperBound)
        XCTAssertEqual(settings.labelGapOffset, VUMeterDisplaySettings.offsetRange.lowerBound)
    }

    func testVUMeterDisplayNormalizationUsesMonitorAndSonicSphereTrim() {
        let referenceLinear = pow(10, -18.0 / 20.0)
        let level = TelemetryLevel(samplePeakLinear: referenceLinear, rmsLinear: referenceLinear / 2, sampleCount: 1)
        let settings = VUMeterDisplaySettings(
            referenceDbFS: -18,
            monitorTrimDb: 6,
            sonicSphereTrimDb: -6
        )

        let input = settings.displayActivity(for: level, role: .input)
        let monitor = settings.displayActivity(for: level, role: .monitor)
        let sonicSphere = settings.displayActivity(for: level, role: .sonicSphere)

        XCTAssertEqual(input, 0.25, accuracy: 0.0001)
        XCTAssertGreaterThan(monitor, input)
        XCTAssertLessThan(sonicSphere, input)
    }

    func testVUMeterDisplaySettingsExposeAdjustableBallisticsDbRange() {
        let settings = VUMeterDisplaySettings(meterMinimumDbFS: -72).clamped()
        let configuration = settings.ballisticsConfiguration

        XCTAssertEqual(configuration.minDb, -72)
        XCTAssertEqual(configuration.maxDb, 0)
    }

    func testVUMeterResponseModeShapesDisplayActivity() {
        let level = TelemetryLevel(samplePeakLinear: 0.04, rmsLinear: 0.02, sampleCount: 1)
        let smooth = VUMeterDisplaySettings(responseMode: .smooth).displayActivity(for: level, role: .input)
        let standard = VUMeterDisplaySettings(responseMode: .standard).displayActivity(for: level, role: .input)
        let fast = VUMeterDisplaySettings(responseMode: .fast).displayActivity(for: level, role: .input)

        XCTAssertLessThan(smooth, standard)
        XCTAssertLessThan(standard, fast)
    }

    func testBridgeAbiSizesMatchCurrentCContract() {
        XCTAssertEqual(vlc2ss_bridge_c_level_size(), 40)
        XCTAssertEqual(vlc2ss_bridge_c_snapshot_size(), 4640)
        XCTAssertEqual(vlc2ss_bridge_c_shared_size(), 4656)
    }
}
