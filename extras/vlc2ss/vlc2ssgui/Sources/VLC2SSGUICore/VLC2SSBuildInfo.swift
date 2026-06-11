import Darwin
import Foundation

public struct VLC2SSBuildInfo: Equatable {
    public let appName: String
    public let version: String
    public let buildNumber: String
    public let gitCommit: String
    public let gitBranch: String
    public let gitRefName: String
    public let gitRefKind: String

    public init(
        appName: String = "VLC2SSGUI",
        version: String = "dev",
        buildNumber: String = "1",
        gitCommit: String = "not embedded",
        gitBranch: String = "not embedded",
        gitRefName: String = "not embedded",
        gitRefKind: String = "not embedded"
    ) {
        self.appName = appName
        self.version = version
        self.buildNumber = buildNumber
        self.gitCommit = gitCommit
        self.gitBranch = gitBranch
        self.gitRefName = gitRefName
        self.gitRefKind = gitRefKind
    }

    public static var current: VLC2SSBuildInfo {
        make(infoDictionary: Bundle.main.infoDictionary ?? [:])
    }

    public static func make(infoDictionary: [String: Any]) -> VLC2SSBuildInfo {
        VLC2SSBuildInfo(
            appName: stringValue(infoDictionary["CFBundleName"], fallback: "VLC2SSGUI"),
            version: stringValue(infoDictionary["CFBundleShortVersionString"], fallback: "dev"),
            buildNumber: stringValue(infoDictionary["CFBundleVersion"], fallback: "1"),
            gitCommit: stringValue(infoDictionary["VLC2SSGitCommit"], fallback: "not embedded"),
            gitBranch: stringValue(infoDictionary["VLC2SSGitBranch"], fallback: "not embedded"),
            gitRefName: stringValue(infoDictionary["VLC2SSGitRefName"], fallback: "not embedded"),
            gitRefKind: stringValue(infoDictionary["VLC2SSGitRefKind"], fallback: "not embedded")
        )
    }

    public var buildDisplay: String {
        "\(version) (\(buildNumber))"
    }

    public var buildHashDisplay: String {
        normalizedGitCommit
    }

    public var shortBuildHashDisplay: String {
        let value = normalizedGitCommit
        guard value != "not embedded", value.count > 12 else {
            return value
        }
        if value.hasSuffix("-dirty") {
            return "\(value.prefix(12))-dirty"
        }
        return String(value.prefix(12))
    }

    private var normalizedGitCommit: String {
        let trimmed = gitCommit.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? "not embedded" : trimmed
    }

    private static func stringValue(_ value: Any?, fallback: String) -> String {
        guard let string = value as? String else {
            return fallback
        }
        let trimmed = string.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty ? fallback : trimmed
    }
}

public enum VLC2SSMachineAddress {
    public typealias HostnameResolver = (UnsafeMutablePointer<CChar>, Int) -> Int32

    private static let cachedCurrent = make()

    public static var current: String {
        cachedCurrent
    }

    public static func make(
        resolver: HostnameResolver = { buffer, length in Darwin.gethostname(buffer, length) }
    ) -> String {
        var buffer = [CChar](repeating: 0, count: 256)
        let result = buffer.withUnsafeMutableBufferPointer { pointer -> Int32 in
            guard let baseAddress = pointer.baseAddress else {
                return -1
            }
            return resolver(baseAddress, pointer.count)
        }
        guard result == 0 else {
            return "unavailable"
        }
        buffer[buffer.count - 1] = 0
        let value = String(cString: buffer)
            .trimmingCharacters(in: .whitespacesAndNewlines)
        return value.isEmpty ? "unavailable" : value
    }
}

public struct VLC2SSRuntimeInfo: Equatable {
    public let buildInfo: VLC2SSBuildInfo
    public let machineAddress: String
    public let guiPID: Int32

    public init(
        buildInfo: VLC2SSBuildInfo = .current,
        machineAddress: String = VLC2SSMachineAddress.current,
        guiPID: Int32 = ProcessInfo.processInfo.processIdentifier
    ) {
        self.buildInfo = buildInfo
        self.machineAddress = machineAddress
        self.guiPID = guiPID
    }

    public static var current: VLC2SSRuntimeInfo {
        VLC2SSRuntimeInfo()
    }
}
