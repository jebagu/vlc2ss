import XCTest
@testable import VLC2SSGUICore

final class VLC2SSPhysicalOutputProbeGateTests: XCTestCase {
    func testReadyMatchingProbeApprovesPhysicalCoreAudioMode() {
        let profile = productionProfile()
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: profile,
            probe: readyProbe()
        )

        XCTAssertTrue(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .physicalCoreAudio)
        XCTAssertEqual(decision.message, "physical output ready")
    }

    func testMissingProductionDeviceRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: .standard,
            probe: readyProbe()
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Select a production CoreAudio device before enabling physical output.")
    }

    func testSystemDefaultProductionDeviceRejectsToSafeAttachMode() {
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: OutputSoundDevice.systemDefaultID,
            productionCoreAudioDeviceNameSnapshot: OutputSoundDevice.systemDefault.name,
            monitorCoreAudioDeviceUID: "monitor-device",
            monitorCoreAudioDeviceNameSnapshot: "Monitor Device"
        )
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: profile,
            probe: readyProbe(deviceUID: OutputSoundDevice.systemDefaultID)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Select a production CoreAudio device before enabling physical output.")
    }

    func testMissingProbeRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: nil
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Run the production route probe before enabling physical output.")
    }

    func testNotReadyProbeUsesProbeMessage() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(ready: false, state: "not_ready", message: "device_missing")
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "device_missing")
    }

    func testMismatchedDeviceRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(deviceUID: "other-device")
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Production probe device does not match the selected CoreAudio device.")
    }

    func testMismatchedRouteRangeRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(channelStart: 1, channelCount: 31)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Production probe route does not match the active channel range.")
    }

    func testInsufficientChannelsRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(outputChannels: 8)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Selected CoreAudio device does not expose enough output channels.")
    }

    func testSampleRateMismatchRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(sampleRateMatch: false, nominalSampleRate: 44_100)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Selected CoreAudio device is not running at 48 kHz.")
    }

    func testMissingFormatFactsRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(formatFactsReady: false)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Selected CoreAudio device format facts are not ready.")
    }

    func testIncompatibleBufferLayoutRejectsToSafeAttachMode() {
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: productionProfile(),
            probe: readyProbe(maxChannelsPerBuffer: 2)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Selected CoreAudio device buffer layout is incompatible.")
    }

    func testUnsupportedProductionChannelCountRejectsToSafeAttachMode() {
        let profile = productionProfile(channelCount: 30)
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: profile,
            probe: readyProbe(channelCount: 30)
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Production route must be 31 or 32 channels before enabling physical output.")
    }

    func testInvalidActiveProfileRouteContractRejectsToSafeAttachMode() {
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: "shared-device",
            productionCoreAudioDeviceNameSnapshot: "Shared Interface",
            productionOutputChannelStart: 0,
            productionOutputChannelCount: 31,
            monitorEnabled: true,
            monitorCoreAudioDeviceUID: "shared-device",
            monitorCoreAudioDeviceNameSnapshot: "Shared Interface",
            monitorOutputChannelStart: 0,
            monitorOutputChannelCount: 2
        )
        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: profile,
            probe: readyProbe(deviceUID: "shared-device")
        )

        XCTAssertFalse(decision.isApproved)
        XCTAssertEqual(decision.outputMode, .safeAttach)
        XCTAssertEqual(decision.message, "Production and Monitor routes overlap on the same CoreAudio device.")
    }

    private func productionProfile(channelCount: UInt32 = 31) -> ActiveProfile {
        ActiveProfile(
            productionCoreAudioDeviceUID: "coreaudio-device-a",
            productionCoreAudioDeviceNameSnapshot: "Sonic Sphere Bridge",
            productionOutputChannelStart: 0,
            productionOutputChannelCount: channelCount
        )
    }

    private func readyProbe(
        ready: Bool = true,
        state: String = "ready",
        formatFactsReady: Bool = true,
        sampleRateMatch: Bool = true,
        deviceUID: String = "coreaudio-device-a",
        outputChannels: UInt32 = 32,
        outputBufferCount: UInt32 = 1,
        maxChannelsPerBuffer: UInt32 = 32,
        nominalSampleRate: Double = 48_000,
        channelStart: UInt32 = 0,
        channelCount: UInt32 = 31,
        message: String = ""
    ) -> RendererProductionProbeResult {
        RendererProductionProbeResult(
            state: state,
            ready: ready,
            physicalProof: false,
            formatFactsReady: formatFactsReady,
            sampleRateMatch: sampleRateMatch,
            deviceUID: deviceUID,
            deviceName: "Sonic Sphere Bridge",
            outputChannels: outputChannels,
            outputBufferCount: outputBufferCount,
            maxChannelsPerBuffer: maxChannelsPerBuffer,
            nominalSampleRate: nominalSampleRate,
            channelStart: channelStart,
            channelCount: channelCount,
            message: message
        )
    }
}
