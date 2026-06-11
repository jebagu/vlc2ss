import Foundation

public enum VLC2SSOutputMode: String, Equatable, Sendable {
    case safeAttach
    case physicalCoreAudio

    public static func launchArguments(for mode: VLC2SSOutputMode) -> [String] {
        switch mode {
        case .safeAttach:
            return [
                "--aout=vlc2ss",
                "--vlc2ss-output=coreaudio",
                "--vlc2ss-enable-coreaudio-output",
                "--vlc2ss-enable-physical-monitor-output",
            ]
        case .physicalCoreAudio:
            return [
                "--aout=vlc2ss",
                "--vlc2ss-output=coreaudio",
                "--vlc2ss-enable-coreaudio-output",
                "--vlc2ss-enable-physical-monitor-output",
            ]
        }
    }

    public var launchArguments: [String] {
        Self.launchArguments(for: self)
    }
}

public struct VLC2SSVLCLaunchTarget: Equatable, Sendable {
    public enum Kind: String, Sendable {
        case externalPluginOverlay
        case stagedPrefix
    }

    public let executableURL: URL
    public let kind: Kind
    public let versionLabel: String
    public let pluginPath: String
    public let dataPath: String
    public let helperPath: String?
    public let outputMode: VLC2SSOutputMode

    public init(
        executableURL: URL,
        kind: Kind,
        versionLabel: String,
        pluginPath: String,
        dataPath: String,
        helperPath: String? = nil,
        outputMode: VLC2SSOutputMode = .safeAttach
    ) {
        self.executableURL = executableURL
        self.kind = kind
        self.versionLabel = versionLabel
        self.pluginPath = pluginPath
        self.dataPath = dataPath
        self.helperPath = helperPath
        self.outputMode = outputMode
    }

    public var launchArguments: [String] {
        outputMode.launchArguments
    }

    public func withOutputMode(_ outputMode: VLC2SSOutputMode) -> VLC2SSVLCLaunchTarget {
        VLC2SSVLCLaunchTarget(
            executableURL: executableURL,
            kind: kind,
            versionLabel: versionLabel,
            pluginPath: pluginPath,
            dataPath: dataPath,
            helperPath: helperPath,
            outputMode: outputMode
        )
    }

    public var displayPath: String {
        executableURL.path
    }

    public var launchEnvironment: [String: String] {
        var values = [
            "VLC_PLUGIN_PATH": pluginPath,
            "VLC_DATA_PATH": dataPath,
        ]
        if let helperPath {
            values["VLC2SS_TELEMETRY_HELPER"] = helperPath
        }
        return values
    }
}

public enum VLC2SSVLCLauncherState: Equatable, Sendable {
    case unavailable(String)
    case ready(VLC2SSVLCLaunchTarget)
    case running(pid: Int32, path: String)
    case failed(String)

    public var statusText: String {
        switch self {
        case .unavailable(let message):
            return message
        case .ready(let target):
            return "\(target.versionLabel) ready"
        case .running(let pid, _):
            return "running pid \(pid)"
        case .failed(let message):
            return message
        }
    }

    public var launchTarget: VLC2SSVLCLaunchTarget? {
        if case .ready(let target) = self {
            return target
        }
        return nil
    }
}

public enum VLC2SSVLCLauncherError: LocalizedError, Equatable {
    case noMatchingTarget
    case validationFailed(String)
    case launchFailed(String)

    public var errorDescription: String? {
        switch self {
        case .noMatchingTarget:
            return "VLC 3.0.23 package missing"
        case .validationFailed(let message):
            return message
        case .launchFailed(let message):
            return message
        }
    }
}

public struct VLC2SSVLCLauncher {
    public static let executableEnvironmentKey = "VLC2SS_VLC_EXECUTABLE"
    public static let prefixEnvironmentKey = "VLC2SS_VLC_PREFIX"
    public static let pluginPathEnvironmentKey = "VLC2SS_VLC_PLUGIN_PATH"
    public static let dataPathEnvironmentKey = "VLC2SS_VLC_DATA_PATH"
    public static let helperPathEnvironmentKey = "VLC2SS_TELEMETRY_HELPER"
    public static let stableVersion = "3.0.23"

    private struct LaunchCandidate {
        let executableURL: URL
        let pluginURL: URL?
        let dataURL: URL?
        let helperURL: URL?
    }

    public var environment: [String: String]
    public var fileManager: FileManager
    public var appSupportDirectory: URL
    public var defaultAppBundleExecutableURL: URL?
    public var repoRoot: URL?
    public var versionProbe: @Sendable (URL) -> String?
    public var processLauncher: @Sendable (VLC2SSVLCLaunchTarget) throws -> Int32

    public init(
        environment: [String: String] = ProcessInfo.processInfo.environment,
        fileManager: FileManager = .default,
        appSupportDirectory: URL = AppPaths.applicationSupportDirectoryURL,
        defaultAppBundleExecutableURL: URL? = URL(fileURLWithPath: "/Applications/VLC.app/Contents/MacOS/VLC", isDirectory: false),
        repoRoot: URL? = AppPaths.repoRoot(),
        versionProbe: @escaping @Sendable (URL) -> String? = { VLC2SSVLCLauncher.probeVersion(executableURL: $0) },
        processLauncher: @escaping @Sendable (VLC2SSVLCLaunchTarget) throws -> Int32 = { try VLC2SSVLCLauncher.runProcess(target: $0) }
    ) {
        self.environment = environment
        self.fileManager = fileManager
        self.appSupportDirectory = appSupportDirectory
        self.defaultAppBundleExecutableURL = defaultAppBundleExecutableURL
        self.repoRoot = repoRoot
        self.versionProbe = versionProbe
        self.processLauncher = processLauncher
    }

    public func discover() -> VLC2SSVLCLauncherState {
        for candidate in launchCandidates() {
            if let target = validate(candidate: candidate) {
                return .ready(target)
            }
        }
        return .unavailable(VLC2SSVLCLauncherError.noMatchingTarget.errorDescription ?? "VLC 3.0.23 package missing")
    }

    public func launch(_ target: VLC2SSVLCLaunchTarget) -> VLC2SSVLCLauncherState {
        do {
            let pid = try processLauncher(target)
            return .running(pid: pid, path: target.executableURL.path)
        } catch {
            return .failed(error.localizedDescription)
        }
    }

    public func launch(
        _ target: VLC2SSVLCLaunchTarget,
        outputMode: VLC2SSOutputMode
    ) -> VLC2SSVLCLauncherState {
        launch(target.withOutputMode(outputMode))
    }

    public func candidateExecutables() -> [URL] {
        launchCandidates().map(\.executableURL)
    }

    private func launchCandidates() -> [LaunchCandidate] {
        var candidates: [URL] = []
        var overlayCandidates: [LaunchCandidate] = []

        if let explicitExecutable = environment[Self.executableEnvironmentKey], !explicitExecutable.isEmpty {
            let executableURL = URL(fileURLWithPath: explicitExecutable, isDirectory: false)
            if let overlay = explicitOverlayCandidate(executableURL: executableURL) {
                overlayCandidates.append(overlay)
            } else {
                candidates.append(executableURL)
            }
        }
        if let explicitPrefix = environment[Self.prefixEnvironmentKey], !explicitPrefix.isEmpty {
            candidates.append(URL(fileURLWithPath: explicitPrefix, isDirectory: true).appendingPathComponent("bin/vlc"))
        }

        let configured = configuredAppSupportCandidates()
        candidates.append(contentsOf: configured.executables)
        overlayCandidates.append(contentsOf: configured.overlays)

        if let repoRoot {
            candidates.append(
                repoRoot
                    .appendingPathComponent("build/vlc2ss-stage/opt/vlc2ss", isDirectory: true)
                    .appendingPathComponent("bin/vlc", isDirectory: false)
            )
        }

        if let repoRoot {
            let stableStage = repoRoot.appendingPathComponent("build/vlc2ss-stable-package/VLC.app/Contents/MacOS", isDirectory: true)
            if let defaultAppBundleExecutableURL {
                overlayCandidates.append(
                    LaunchCandidate(
                        executableURL: defaultAppBundleExecutableURL,
                        pluginURL: stableStage.appendingPathComponent("plugins", isDirectory: true),
                        dataURL: stableStage.appendingPathComponent("share", isDirectory: true),
                        helperURL: stableStage.appendingPathComponent("bin/vlc2ss-telemetry-dump", isDirectory: false)
                    )
                )
            }
        } else if let defaultAppBundleExecutableURL,
                  let overlay = explicitOverlayCandidate(executableURL: defaultAppBundleExecutableURL) {
            overlayCandidates.append(overlay)
        }

        let allCandidates = overlayCandidates + candidates.map {
            LaunchCandidate(executableURL: $0, pluginURL: nil, dataURL: nil, helperURL: nil)
        }

        var seen = Set<String>()
        return allCandidates.filter { candidate in
            let key = [
                candidate.executableURL.standardizedFileURL.path,
                candidate.pluginURL?.standardizedFileURL.path ?? "",
                candidate.dataURL?.standardizedFileURL.path ?? "",
            ].joined(separator: "\u{1f}")
            guard !seen.contains(key) else { return false }
            seen.insert(key)
            return true
        }
    }

    private func explicitOverlayCandidate(executableURL: URL) -> LaunchCandidate? {
        guard let pluginPath = environment[Self.pluginPathEnvironmentKey], !pluginPath.isEmpty,
              let dataPath = environment[Self.dataPathEnvironmentKey], !dataPath.isEmpty else {
            return nil
        }
        let helperPath = environment[Self.helperPathEnvironmentKey]
        return LaunchCandidate(
            executableURL: executableURL,
            pluginURL: URL(fileURLWithPath: pluginPath, isDirectory: true),
            dataURL: URL(fileURLWithPath: dataPath, isDirectory: true),
            helperURL: helperPath.flatMap {
                $0.isEmpty ? nil : URL(fileURLWithPath: $0, isDirectory: false)
            }
        )
    }

    public func validate(executableURL: URL) -> VLC2SSVLCLaunchTarget? {
        validate(
            candidate: LaunchCandidate(
                executableURL: executableURL,
                pluginURL: nil,
                dataURL: nil,
                helperURL: nil
            )
        )
    }

    private func validate(candidate: LaunchCandidate) -> VLC2SSVLCLaunchTarget? {
        let executableURL = candidate.executableURL
        let path = candidate.executableURL.standardizedFileURL.path
        guard fileManager.isExecutableFile(atPath: path) else {
            return nil
        }
        // build-v2/vlc-static is deprecated VLC 4 harness-only, not a launch target.
        guard !path.contains("/build-v2/"), executableURL.lastPathComponent != "vlc-static" else {
            return nil
        }

        if let pluginURL = candidate.pluginURL,
           let dataURL = candidate.dataURL,
           let overlayTarget = validateExternalPluginOverlay(
                executableURL: executableURL,
                pluginURL: pluginURL,
                dataURL: dataURL,
                helperURL: candidate.helperURL
           ) {
            return overlayTarget
        }
        if let prefixTarget = validatePrefixExecutable(executableURL) {
            return prefixTarget
        }
        return nil
    }

    private func configuredAppSupportCandidates() -> (executables: [URL], overlays: [LaunchCandidate]) {
        let executableFile = appSupportDirectory.appendingPathComponent("vlc-executable-path.txt")
        let prefixFile = appSupportDirectory.appendingPathComponent("vlc-prefix-path.txt")
        let pluginFile = appSupportDirectory.appendingPathComponent("vlc-plugin-path.txt")
        let dataFile = appSupportDirectory.appendingPathComponent("vlc-data-path.txt")
        let helperFile = appSupportDirectory.appendingPathComponent("vlc-helper-path.txt")
        var candidates: [URL] = []
        var overlays: [LaunchCandidate] = []
        if let path = readSingleLine(executableFile), !path.isEmpty {
            let executableURL = URL(fileURLWithPath: path, isDirectory: false)
            if let pluginPath = readSingleLine(pluginFile), !pluginPath.isEmpty,
               let dataPath = readSingleLine(dataFile), !dataPath.isEmpty {
                let helperPath = readSingleLine(helperFile)
                overlays.append(
                    LaunchCandidate(
                        executableURL: executableURL,
                        pluginURL: URL(fileURLWithPath: pluginPath, isDirectory: true),
                        dataURL: URL(fileURLWithPath: dataPath, isDirectory: true),
                        helperURL: helperPath.flatMap {
                            $0.isEmpty ? nil : URL(fileURLWithPath: $0, isDirectory: false)
                        }
                    )
                )
            } else {
                candidates.append(executableURL)
            }
        }
        if let path = readSingleLine(prefixFile), !path.isEmpty {
            candidates.append(URL(fileURLWithPath: path, isDirectory: true).appendingPathComponent("bin/vlc"))
        }
        return (candidates, overlays)
    }

    private func readSingleLine(_ url: URL) -> String? {
        guard let data = try? Data(contentsOf: url),
              let text = String(data: data, encoding: .utf8) else {
            return nil
        }
        return text
            .split(whereSeparator: \.isNewline)
            .first
            .map { String($0).trimmingCharacters(in: .whitespacesAndNewlines) }
    }

    private func validateExternalPluginOverlay(
        executableURL: URL,
        pluginURL: URL,
        dataURL: URL,
        helperURL: URL?
    ) -> VLC2SSVLCLaunchTarget? {
        guard let appURL = appBundleURL(for: executableURL) else { return nil }
        guard appBundleVersion(appURL) == Self.stableVersion else {
            return nil
        }
        guard isPristineVLCAppBundle(appURL),
              hasPlugin(at: pluginURL),
              hasRendererPack(at: dataURL.appendingPathComponent("vlc2ss/renderers", isDirectory: true)) else {
            return nil
        }
        return VLC2SSVLCLaunchTarget(
            executableURL: executableURL,
            kind: .externalPluginOverlay,
            versionLabel: "VLC \(Self.stableVersion)",
            pluginPath: pluginURL.path,
            dataPath: dataURL.path,
            helperPath: helperURL?.path
        )
    }

    private func validatePrefixExecutable(_ executableURL: URL) -> VLC2SSVLCLaunchTarget? {
        guard executableURL.lastPathComponent == "vlc",
              executableURL.deletingLastPathComponent().lastPathComponent == "bin" else {
            return nil
        }
        let prefix = executableURL.deletingLastPathComponent().deletingLastPathComponent()
        guard hasPlugin(at: prefix.appendingPathComponent("lib/vlc/plugins", isDirectory: true)),
              hasRendererPack(at: prefix.appendingPathComponent("share/vlc/vlc2ss/renderers", isDirectory: true)),
              let version = versionProbe(executableURL),
              version.contains(Self.stableVersion) else {
            return nil
        }
        return VLC2SSVLCLaunchTarget(
            executableURL: executableURL,
            kind: .stagedPrefix,
            versionLabel: "VLC \(Self.stableVersion)",
            pluginPath: prefix.appendingPathComponent("lib/vlc/plugins", isDirectory: true).path,
            dataPath: prefix.appendingPathComponent("share/vlc", isDirectory: true).path,
            helperPath: prefix.appendingPathComponent("bin/vlc2ss-telemetry-dump", isDirectory: false).path
        )
    }

    private func appBundleURL(for executableURL: URL) -> URL? {
        let components = executableURL.standardizedFileURL.pathComponents
        guard let appIndex = components.lastIndex(where: { $0.hasSuffix(".app") }) else {
            return nil
        }
        let appPath = "/" + components[1...appIndex].joined(separator: "/")
        let appURL = URL(fileURLWithPath: appPath, isDirectory: true)
        let macOSURL = appURL.appendingPathComponent("Contents/MacOS", isDirectory: true)
        guard executableURL.standardizedFileURL.path == macOSURL.appendingPathComponent("VLC").path else {
            return nil
        }
        return appURL
    }

    private func appBundleVersion(_ appURL: URL) -> String? {
        let infoURL = appURL.appendingPathComponent("Contents/Info.plist")
        guard let dictionary = NSDictionary(contentsOf: infoURL) as? [String: Any] else {
            return nil
        }
        return dictionary["CFBundleShortVersionString"] as? String
    }

    private func hasPlugin(at pluginRoot: URL) -> Bool {
        let direct = pluginRoot.appendingPathComponent("libvlc2ss_plugin.dylib")
        let audioOutput = pluginRoot.appendingPathComponent("audio_output/libvlc2ss_plugin.dylib")
        return fileManager.fileExists(atPath: direct.path) || fileManager.fileExists(atPath: audioOutput.path)
    }

    private func isPristineVLCAppBundle(_ appURL: URL) -> Bool {
        let macOSURL = appURL.appendingPathComponent("Contents/MacOS", isDirectory: true)
        guard let enumerator = fileManager.enumerator(atPath: macOSURL.path) else {
            return false
        }
        for case let item as String in enumerator {
            if item.localizedCaseInsensitiveContains("vlc2ss") {
                return false
            }
        }
        return true
    }

    private func hasRendererPack(at rendererRoot: URL) -> Bool {
        var isDirectory: ObjCBool = false
        guard fileManager.fileExists(atPath: rendererRoot.path, isDirectory: &isDirectory),
              isDirectory.boolValue else {
            return false
        }
        let flatRenderer = rendererRoot.appendingPathComponent("stereo_2_0.json")
        let packagedRenderer = rendererRoot
            .appendingPathComponent("stereo_2_0", isDirectory: true)
            .appendingPathComponent("stereo_2_0.renderer.json", isDirectory: false)
        return fileManager.fileExists(atPath: flatRenderer.path) ||
            fileManager.fileExists(atPath: packagedRenderer.path)
    }

    public static func runProcess(target: VLC2SSVLCLaunchTarget) throws -> Int32 {
        let process = Process()
        process.executableURL = target.executableURL
        process.arguments = target.launchArguments
        process.environment = ProcessInfo.processInfo.environment.merging(target.launchEnvironment) { _, new in new }
        try process.run()
        return process.processIdentifier
    }

    public static func probeVersion(executableURL: URL) -> String? {
        let process = Process()
        let pipe = Pipe()
        process.executableURL = executableURL
        process.arguments = ["--version"]
        process.standardOutput = pipe
        process.standardError = pipe
        do {
            try process.run()
            process.waitUntilExit()
        } catch {
            return nil
        }
        let data = pipe.fileHandleForReading.readDataToEndOfFile()
        return String(data: data, encoding: .utf8)
    }
}
