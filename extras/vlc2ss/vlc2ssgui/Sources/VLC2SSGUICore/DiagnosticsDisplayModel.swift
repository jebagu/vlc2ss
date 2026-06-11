import Foundation

public struct DiagnosticsFact: Equatable {
    public let label: String
    public let value: String

    public init(label: String, value: String) {
        self.label = label
        self.value = value
    }
}

public struct DiagnosticsOverviewModel: Equatable {
    public let facts: [DiagnosticsFact]
    public let lastErrorIsWarning: Bool
    public let transportIsActive: Bool

    public init(
        snapshot: TelemetrySnapshot,
        appName: String,
        machineAddress: String,
        guiPID: Int32,
        buildDisplay: String,
        shortBuildHashDisplay: String
    ) {
        let sampleRate = snapshot.sampleRate == 0 ? "unavailable Hz" : "\(snapshot.sampleRate) Hz"
        let sourceSummary = snapshot.inputLayoutName.isEmpty ? "unavailable" : snapshot.inputLayoutName
        let audioSummary = "\(snapshot.inputChannelCount) in -> \(snapshot.outputChannelCount) out @ \(sampleRate)"
        let lastError = snapshot.displayError.isEmpty ? "none" : snapshot.displayError

        facts = [
            DiagnosticsFact(label: "App", value: appName),
            DiagnosticsFact(label: "Machine Address", value: machineAddress),
            DiagnosticsFact(label: "Last Error", value: lastError),
            DiagnosticsFact(label: "Source", value: sourceSummary),
            DiagnosticsFact(label: "Audio", value: audioSummary),
            DiagnosticsFact(label: "GUI PID", value: "\(guiPID)"),
            DiagnosticsFact(label: "VLC Writer PID", value: snapshot.writerPID == 0 ? "unavailable" : "\(snapshot.writerPID)"),
            DiagnosticsFact(label: "Build", value: buildDisplay),
            DiagnosticsFact(label: "Build Hash", value: shortBuildHashDisplay)
        ]
        lastErrorIsWarning = !snapshot.displayError.isEmpty
        transportIsActive = snapshot.isActiveTransport
    }
}

public enum DiagnosticsLogReader {
    public static func warningAndErrorLines(from text: String, maxLines: Int = 20) -> [String] {
        guard maxLines > 0 else {
            return []
        }
        return text
            .split(separator: "\n", omittingEmptySubsequences: false)
            .map(String.init)
            .filter { $0.contains("[WARNING]") || $0.contains("[ERROR]") }
            .suffix(maxLines)
    }
}

public struct DiagnosticsBundleContext {
    public let snapshot: TelemetrySnapshot
    public let inventory: RendererInventoryResult
    public let activeProfile: ActiveProfile
    public let activeProfilePath: String
    public let appName: String
    public let appVersion: String
    public let appBuild: String
    public let appBuildHash: String
    public let machineAddress: String
    public let guiPID: Int32
    public let sourceSummary: String
    public let audioSummary: String
    public let logFilePath: String

    public init(
        snapshot: TelemetrySnapshot,
        inventory: RendererInventoryResult,
        activeProfile: ActiveProfile,
        activeProfilePath: String,
        appName: String,
        appVersion: String,
        appBuild: String,
        appBuildHash: String,
        machineAddress: String,
        guiPID: Int32,
        sourceSummary: String,
        audioSummary: String,
        logFilePath: String = AppLogger.logFilePath
    ) {
        self.snapshot = snapshot
        self.inventory = inventory
        self.activeProfile = activeProfile
        self.activeProfilePath = activeProfilePath
        self.appName = appName
        self.appVersion = appVersion
        self.appBuild = appBuild
        self.appBuildHash = appBuildHash
        self.machineAddress = machineAddress
        self.guiPID = guiPID
        self.sourceSummary = sourceSummary
        self.audioSummary = audioSummary
        self.logFilePath = logFilePath
    }
}

public enum DiagnosticsBundleService {
    public static let notPreparedText = "Diagnostics bundle not prepared."

    public static func makeBundle(context: DiagnosticsBundleContext) -> String {
        DiagnosticsBundle.make(
            snapshot: context.snapshot,
            inventory: context.inventory,
            activeProfile: context.activeProfile,
            activeProfilePath: context.activeProfilePath,
            appName: context.appName,
            appVersion: context.appVersion,
            appBuild: context.appBuild,
            appBuildHash: context.appBuildHash,
            machineAddress: context.machineAddress,
            guiPID: context.guiPID,
            sourceSummary: context.sourceSummary,
            audioSummary: context.audioSummary,
            logFilePath: context.logFilePath
        )
    }
}
