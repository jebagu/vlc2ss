import XCTest
@testable import VLC2SSGUICore

final class AppLoggerTests: XCTestCase {
    func testLoggerPathIsDeterministicUnderUserLogsDirectory() {
        XCTAssertEqual(AppLogger.logFileURL.lastPathComponent, "VLC2SSGUI.log")
        XCTAssertEqual(AppLogger.logDirectoryURL.lastPathComponent, "VLC2SSGUI")
        XCTAssertTrue(AppLogger.logFilePath.contains("/Library/Logs/VLC2SSGUI/VLC2SSGUI.log"))
        XCTAssertEqual(AppLogger.subsystem, "app.vlc2ss.gui")
    }
}
