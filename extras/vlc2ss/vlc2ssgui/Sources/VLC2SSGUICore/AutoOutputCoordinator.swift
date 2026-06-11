import Foundation

public enum AutoOutputCoordinatorAction: Equatable, Sendable {
    case none
    case startVLC2SS
    case waitForProvider
    case probeProduction
    case activateProduction
}

public struct AutoOutputCoordinatorState: Equatable, Sendable {
    public let primaryStatus: String
    public let blockingReason: String
    public let startButtonTitle: String
    public let isRunning: Bool
    public let localMonitorAvailable: Bool
    public let sonicSphereAvailable: Bool
    public let action: AutoOutputCoordinatorAction
}

public enum AutoOutputCoordinator {
    public static func evaluate(
        launcherState: VLC2SSVLCLauncherState,
        profile: ActiveProfile,
        snapshot: TelemetrySnapshot,
        productionProbe: RendererProductionProbeResult?
    ) -> AutoOutputCoordinatorState {
        let hasProvider = !snapshot.providerID.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
        let hasTarget = launcherState.launchTarget != nil
        let localMonitorActive = snapshot.monitorBackendPrepared ||
            snapshot.monitorBackendStreamOpen ||
            snapshot.monitorBackendPhysicalOutputEnabled ||
            snapshot.status == .active

        if !hasProvider {
            return AutoOutputCoordinatorState(
                primaryStatus: localMonitorActive ? "Local monitor active" : "Ready to start",
                blockingReason: hasTarget ? "Start VLC2SS and play media." : launcherState.statusText,
                startButtonTitle: "Start VLC2SS",
                isRunning: false,
                localMonitorAvailable: localMonitorActive,
                sonicSphereAvailable: false,
                action: hasTarget ? .startVLC2SS : .none
            )
        }

        let decision = VLC2SSPhysicalOutputProbeGate.evaluate(
            profile: profile,
            probe: productionProbe
        )

        if productionProbe == nil && productionDeviceIsSelectable(profile) {
            return AutoOutputCoordinatorState(
                primaryStatus: "Local monitor active",
                blockingReason: "Checking Sonic Sphere output.",
                startButtonTitle: "Running",
                isRunning: true,
                localMonitorAvailable: true,
                sonicSphereAvailable: false,
                action: .probeProduction
            )
        }

        if decision.isApproved {
            let sonicSphereActive = snapshot.backendStreamOpen ||
                snapshot.backendPhysicalProof
            return AutoOutputCoordinatorState(
                primaryStatus: sonicSphereActive ? "Sonic Sphere active" : "Sonic Sphere ready",
                blockingReason: sonicSphereActive ? "" : "Activating Sonic Sphere output.",
                startButtonTitle: "Running",
                isRunning: true,
                localMonitorAvailable: true,
                sonicSphereAvailable: sonicSphereActive,
                action: sonicSphereActive ? .none : .activateProduction
            )
        }

        return AutoOutputCoordinatorState(
            primaryStatus: "Local monitor active",
            blockingReason: userFacingReason(for: decision.message),
            startButtonTitle: "Running",
            isRunning: true,
            localMonitorAvailable: true,
            sonicSphereAvailable: false,
            action: .none
        )
    }

    private static func productionDeviceIsSelectable(_ profile: ActiveProfile) -> Bool {
        let trimmed = profile.productionCoreAudioDeviceUID.trimmingCharacters(in: .whitespacesAndNewlines)
        return !trimmed.isEmpty &&
            trimmed != OutputSoundDevice.notSetID &&
            trimmed != OutputSoundDevice.systemDefaultID
    }

    private static func userFacingReason(for message: String) -> String {
        switch message {
        case "Select a production CoreAudio device before enabling physical output.":
            return "Output 2 not selected."
        case "Production route must be 31 or 32 channels before enabling physical output.":
            return "Output 2 must be 31 or 32 channels."
        case "Run the production route probe before enabling physical output.":
            return "Checking Sonic Sphere output."
        case "Selected CoreAudio device is not running at 48 kHz.":
            return "Set Output 2 to 48 kHz."
        case "Selected CoreAudio device does not expose enough output channels.":
            return "Output 2 does not expose enough channels."
        case "Selected CoreAudio device buffer layout is incompatible.":
            return "Output 2 buffer layout is incompatible."
        default:
            return message.isEmpty ? "Sonic Sphere output unavailable." : message
        }
    }
}
