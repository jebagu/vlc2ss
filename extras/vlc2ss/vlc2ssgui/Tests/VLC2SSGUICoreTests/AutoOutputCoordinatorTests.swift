import XCTest
@testable import VLC2SSGUICore

final class AutoOutputCoordinatorTests: XCTestCase {
    func testOutput2NotSetAllowsLocalMonitorAndBlocksSonicSphere() {
        let state = AutoOutputCoordinator.evaluate(
            launcherState: readyLauncherState(),
            profile: ActiveProfile.standard,
            snapshot: TelemetrySnapshot(
                status: .active,
                providerID: "vlc2ss-test",
                monitorBackendPhysicalOutputEnabled: true,
                monitorBackendPrepared: true
            ),
            productionProbe: nil
        )

        XCTAssertEqual(state.primaryStatus, "Local monitor active")
        XCTAssertEqual(state.blockingReason, "Output 2 not selected.")
        XCTAssertTrue(state.localMonitorAvailable)
        XCTAssertFalse(state.sonicSphereAvailable)
        XCTAssertEqual(state.action, AutoOutputCoordinatorAction.none)
    }

    func testProviderMissingAsksToStartPlaybackWithoutFailure() {
        let state = AutoOutputCoordinator.evaluate(
            launcherState: readyLauncherState(),
            profile: profileWithOutput2(),
            snapshot: TelemetrySnapshot(status: .noProvider),
            productionProbe: nil
        )

        XCTAssertEqual(state.primaryStatus, "Ready to start")
        XCTAssertEqual(state.blockingReason, "Start VLC2SS and play media.")
        XCTAssertEqual(state.startButtonTitle, "Start VLC2SS")
        XCTAssertEqual(state.action, .startVLC2SS)
    }

    func testProviderActiveWithOutput2SchedulesProbe() {
        let state = AutoOutputCoordinator.evaluate(
            launcherState: readyLauncherState(),
            profile: profileWithOutput2(),
            snapshot: TelemetrySnapshot(status: .active, providerID: "vlc2ss-test"),
            productionProbe: nil
        )

        XCTAssertEqual(state.primaryStatus, "Local monitor active")
        XCTAssertEqual(state.blockingReason, "Checking Sonic Sphere output.")
        XCTAssertEqual(state.action, .probeProduction)
    }

    func testApprovedProbeSchedulesActivationUntilBackendIsOpen() {
        let state = AutoOutputCoordinator.evaluate(
            launcherState: readyLauncherState(),
            profile: profileWithOutput2(),
            snapshot: TelemetrySnapshot(status: .active, providerID: "vlc2ss-test"),
            productionProbe: readyProbe()
        )

        XCTAssertEqual(state.primaryStatus, "Sonic Sphere ready")
        XCTAssertEqual(state.blockingReason, "Activating Sonic Sphere output.")
        XCTAssertEqual(state.action, .activateProduction)
    }

    func testInvalidProbeKeepsLocalMonitorAndShowsFix() {
        let probe = RendererProductionProbeResult(
            state: "ready",
            ready: true,
            physicalProof: false,
            formatFactsReady: true,
            sampleRateMatch: false,
            deviceUID: "coreaudio-device-a",
            deviceName: "Output 2",
            outputChannels: 32,
            outputBufferCount: 1,
            maxChannelsPerBuffer: 32,
            nominalSampleRate: 44100,
            channelStart: 0,
            channelCount: 31,
            message: "coreaudio_capability_ok"
        )

        let state = AutoOutputCoordinator.evaluate(
            launcherState: readyLauncherState(),
            profile: profileWithOutput2(),
            snapshot: TelemetrySnapshot(status: .active, providerID: "vlc2ss-test"),
            productionProbe: probe
        )

        XCTAssertEqual(state.primaryStatus, "Local monitor active")
        XCTAssertEqual(state.blockingReason, "Set Output 2 to 48 kHz.")
        XCTAssertTrue(state.localMonitorAvailable)
        XCTAssertFalse(state.sonicSphereAvailable)
        XCTAssertEqual(state.action, AutoOutputCoordinatorAction.none)
    }

    private func readyLauncherState() -> VLC2SSVLCLauncherState {
        .ready(
            VLC2SSVLCLaunchTarget(
                executableURL: URL(fileURLWithPath: "/Applications/VLC.app/Contents/MacOS/VLC"),
                kind: .externalPluginOverlay,
                versionLabel: "VLC 3.0.23",
                pluginPath: "/tmp/plugins",
                dataPath: "/tmp/share"
            )
        )
    }

    private func profileWithOutput2() -> ActiveProfile {
        ActiveProfile(
            productionCoreAudioDeviceUID: "coreaudio-device-a",
            productionCoreAudioDeviceNameSnapshot: "Output 2",
            productionOutputChannelStart: 0,
            productionOutputChannelCount: 31
        )
    }

    private func readyProbe() -> RendererProductionProbeResult {
        RendererProductionProbeResult(
            state: "ready",
            ready: true,
            physicalProof: false,
            formatFactsReady: true,
            sampleRateMatch: true,
            deviceUID: "coreaudio-device-a",
            deviceName: "Output 2",
            outputChannels: 32,
            outputBufferCount: 1,
            maxChannelsPerBuffer: 32,
            nominalSampleRate: 48000,
            channelStart: 0,
            channelCount: 31,
            message: "coreaudio_capability_ok"
        )
    }
}
