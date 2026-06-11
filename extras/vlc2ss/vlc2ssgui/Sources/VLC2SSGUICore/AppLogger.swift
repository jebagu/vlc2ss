import Foundation
import OSLog

public enum AppLogLevel: String {
    case debug = "DEBUG"
    case info = "INFO"
    case notice = "NOTICE"
    case warning = "WARNING"
    case error = "ERROR"

    var osLogType: OSLogType {
        switch self {
        case .debug:
            return .debug
        case .info:
            return .info
        case .notice, .warning:
            return .default
        case .error:
            return .error
        }
    }
}

public final class AppLogger {
    public static let subsystem = "app.vlc2ss.gui"
    public static let logDirectoryURL = FileManager.default.homeDirectoryForCurrentUser
        .appendingPathComponent("Library/Logs/VLC2SSGUI", isDirectory: true)
    public static let logFileURL = logDirectoryURL.appendingPathComponent("VLC2SSGUI.log", isDirectory: false)
    public static let shared = AppLogger()

    private let queue = DispatchQueue(label: "app.vlc2ss.gui.logger", qos: .utility)
    private let formatter: ISO8601DateFormatter
    private let osLogger = Logger(subsystem: subsystem, category: "runtime")
    private var fileHandle: FileHandle?

    private init() {
        let formatter = ISO8601DateFormatter()
        formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        formatter.timeZone = .current
        self.formatter = formatter
        queue.sync {
            bootstrapLogFile()
            append("--------------------------------------------------------------------------------")
            append("[\(timestamp())] [NOTICE] [logger] Session started. Log file: \(Self.logFilePath)")
        }
    }

    public static var logFilePath: String {
        logFileURL.path
    }

    public func debug(category: String, _ message: String) {
        log(.debug, category: category, message)
    }

    public func info(category: String, _ message: String) {
        log(.info, category: category, message)
    }

    public func notice(category: String, _ message: String) {
        log(.notice, category: category, message)
    }

    public func warning(category: String, _ message: String) {
        log(.warning, category: category, message)
    }

    public func error(category: String, _ message: String) {
        log(.error, category: category, message)
    }

    public func log(_ level: AppLogLevel, category: String, _ message: String) {
        queue.async {
            let line = "[\(self.timestamp())] [\(level.rawValue)] [\(category)] \(message)"
            self.osLogger.log(level: level.osLogType, "\(line, privacy: .public)")
            self.append(line)
        }
    }

    public static func recentWarningAndErrorLines(maxLines: Int = 20) -> [String] {
        guard maxLines > 0,
              let text = try? String(contentsOf: logFileURL, encoding: .utf8) else {
            return []
        }
        return DiagnosticsLogReader.warningAndErrorLines(from: text, maxLines: maxLines)
    }

    private func bootstrapLogFile() {
        let fileManager = FileManager.default
        try? fileManager.createDirectory(at: Self.logDirectoryURL, withIntermediateDirectories: true)

        if !fileManager.fileExists(atPath: Self.logFileURL.path) {
            fileManager.createFile(atPath: Self.logFileURL.path, contents: nil)
        }

        fileHandle = try? FileHandle(forWritingTo: Self.logFileURL)
        _ = try? fileHandle?.seekToEnd()
    }

    private func append(_ line: String) {
        guard let data = (line + "\n").data(using: .utf8) else {
            return
        }
        try? fileHandle?.write(contentsOf: data)
    }

    private func timestamp() -> String {
        formatter.string(from: Date())
    }
}
