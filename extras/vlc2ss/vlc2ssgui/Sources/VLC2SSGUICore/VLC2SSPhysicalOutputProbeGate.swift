import Foundation

public struct VLC2SSPhysicalOutputProbeDecision: Equatable, Sendable {
    public let isApproved: Bool
    public let outputMode: VLC2SSOutputMode
    public let message: String

    public static func approved(_ message: String = "physical output ready") -> VLC2SSPhysicalOutputProbeDecision {
        VLC2SSPhysicalOutputProbeDecision(
            isApproved: true,
            outputMode: .physicalCoreAudio,
            message: message
        )
    }

    public static func rejected(_ message: String) -> VLC2SSPhysicalOutputProbeDecision {
        VLC2SSPhysicalOutputProbeDecision(
            isApproved: false,
            outputMode: .safeAttach,
            message: message
        )
    }
}

public enum VLC2SSPhysicalOutputProbeGate {
    public static let expectedSampleRate = 48_000.0
    public static let supportedProductionChannelCounts: Set<UInt32> = [31, 32]

    public static func evaluate(
        profile: ActiveProfile,
        probe: RendererProductionProbeResult?
    ) -> VLC2SSPhysicalOutputProbeDecision {
        do {
            try profile.validateRouteContract()
        } catch {
            return .rejected(error.localizedDescription)
        }

        guard profile.productionCoreAudioDeviceUID != OutputSoundDevice.notSetID,
              profile.productionCoreAudioDeviceUID != OutputSoundDevice.systemDefaultID,
              !profile.productionCoreAudioDeviceUID.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else {
            return .rejected("Select a production CoreAudio device before enabling physical output.")
        }

        guard supportedProductionChannelCounts.contains(profile.productionOutputChannelCount) else {
            return .rejected("Production route must be 31 or 32 channels before enabling physical output.")
        }

        guard let probe else {
            return .rejected("Run the production route probe before enabling physical output.")
        }

        guard probe.ready else {
            return .rejected(probe.message.isEmpty ? "Production route probe is not ready." : probe.message)
        }

        guard probe.deviceUID == profile.productionCoreAudioDeviceUID else {
            return .rejected("Production probe device does not match the selected CoreAudio device.")
        }

        guard probe.channelStart == profile.productionOutputChannelStart,
              probe.channelCount == profile.productionOutputChannelCount else {
            return .rejected("Production probe route does not match the active channel range.")
        }

        guard let routeEnd = rangeEnd(
            start: profile.productionOutputChannelStart,
            count: profile.productionOutputChannelCount
        ),
              routeEnd <= probe.outputChannels else {
            return .rejected("Selected CoreAudio device does not expose enough output channels.")
        }

        guard probe.sampleRateMatch,
              probe.nominalSampleRate > 0,
              abs(probe.nominalSampleRate - expectedSampleRate) < 1.0 else {
            return .rejected("Selected CoreAudio device is not running at 48 kHz.")
        }

        guard probe.formatFactsReady else {
            return .rejected("Selected CoreAudio device format facts are not ready.")
        }

        guard probe.outputBufferCount > 0,
              probe.maxChannelsPerBuffer >= profile.productionOutputChannelCount else {
            return .rejected("Selected CoreAudio device buffer layout is incompatible.")
        }

        return .approved()
    }

    private static func rangeEnd(start: UInt32, count: UInt32) -> UInt32? {
        guard count > 0, start <= UInt32.max - count else {
            return nil
        }
        return start + count
    }
}
