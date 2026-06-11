import Foundation
import VLC2SSTelemetryBridge

public enum AppPaths {
    public static var applicationSupportDirectoryURL: URL {
        if let path = ProcessInfo.processInfo.environment["VLC2SS_APPLICATION_SUPPORT_DIR"], !path.isEmpty {
            return URL(fileURLWithPath: path, isDirectory: true)
        }
        return FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/Application Support/VLC2SS", isDirectory: true)
    }

    public static var activeProfileURL: URL {
        if let path = ProcessInfo.processInfo.environment["VLC2SS_ACTIVE_PROFILE_PATH"], !path.isEmpty {
            return URL(fileURLWithPath: path, isDirectory: false)
        }
        return applicationSupportDirectoryURL.appendingPathComponent("active-profile.json", isDirectory: false)
    }

    public static func repoRoot(startingAt start: URL? = nil) -> URL? {
        if let envRoot = ProcessInfo.processInfo.environment["VLC2SS_REPO_ROOT"], !envRoot.isEmpty {
            return URL(fileURLWithPath: envRoot)
        }

        var candidates: [URL] = []
        if let start {
            candidates.append(start)
        }
        candidates.append(URL(fileURLWithPath: FileManager.default.currentDirectoryPath))
        candidates.append(Bundle.main.bundleURL)

        for candidate in candidates {
            if let root = ascendForRepoRoot(from: candidate) {
                return root
            }
        }
        return nil
    }

    public static var defaultRendererRoot: URL? {
        if let envRoot = ProcessInfo.processInfo.environment["VLC2SS_REPO_ROOT"], !envRoot.isEmpty {
            return URL(fileURLWithPath: envRoot)
                .appendingPathComponent("modules/audio_output/vlc2ss/renderers")
        }

        if let resourceRoot = Bundle.main.resourceURL?.appendingPathComponent("renderers"),
           FileManager.default.fileExists(atPath: resourceRoot.path) {
            return resourceRoot
        }

        return repoRoot()?.appendingPathComponent("modules/audio_output/vlc2ss/renderers")
    }

    public static var telemetryRegistryPath: String {
        var buffer = [CChar](repeating: 0, count: 4096)
        let ok = buffer.withUnsafeMutableBufferPointer { pointer in
            vlc2ss_bridge_registry_dir(pointer.baseAddress, pointer.count)
        }
        guard ok == 0 else {
            return "unavailable"
        }
        return String(cString: buffer)
    }

    private static func ascendForRepoRoot(from url: URL) -> URL? {
        var current = url
        if current.pathExtension == "app" {
            current.deleteLastPathComponent()
        }
        for _ in 0..<12 {
            let rendererRoot = current.appendingPathComponent("modules/audio_output/vlc2ss/renderers")
            if FileManager.default.fileExists(atPath: rendererRoot.path) {
                return current
            }
            let parent = current.deletingLastPathComponent()
            if parent.path == current.path {
                break
            }
            current = parent
        }
        return nil
    }
}
