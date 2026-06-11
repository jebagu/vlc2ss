import XCTest
@testable import VLC2SSGUICore

final class VLC2SSBuildInfoTests: XCTestCase {
    func testBuildInfoUsesFallbacksWhenBundleKeysAreMissing() {
        let info = VLC2SSBuildInfo.make(infoDictionary: [:])

        XCTAssertEqual(info.appName, "VLC2SSGUI")
        XCTAssertEqual(info.version, "dev")
        XCTAssertEqual(info.buildNumber, "1")
        XCTAssertEqual(info.buildDisplay, "dev (1)")
        XCTAssertEqual(info.buildHashDisplay, "not embedded")
        XCTAssertEqual(info.shortBuildHashDisplay, "not embedded")
    }

    func testBuildInfoFormatsEmbeddedHashValues() {
        let info = VLC2SSBuildInfo.make(infoDictionary: [
            "CFBundleName": "VLC2SSGUI",
            "CFBundleShortVersionString": "0.1.0",
            "CFBundleVersion": "7",
            "VLC2SSGitCommit": "1234567890abcdef-dirty",
            "VLC2SSGitBranch": "codex/ui-port",
            "VLC2SSGitRefName": "codex/ui-port",
            "VLC2SSGitRefKind": "branch"
        ])

        XCTAssertEqual(info.buildDisplay, "0.1.0 (7)")
        XCTAssertEqual(info.buildHashDisplay, "1234567890abcdef-dirty")
        XCTAssertEqual(info.shortBuildHashDisplay, "1234567890ab-dirty")
        XCTAssertEqual(info.gitRefName, "codex/ui-port")
        XCTAssertEqual(info.gitRefKind, "branch")
    }

    func testMachineAddressUsesInjectedNonNetworkHostnameResolver() {
        let address = VLC2SSMachineAddress.make { buffer, _ in
            let hostname = Array("studio-host".utf8CString)
            for (index, byte) in hostname.enumerated() {
                buffer[index] = byte
            }
            return 0
        }

        XCTAssertEqual(address, "studio-host")
    }

    func testMachineAddressFallsBackWhenHostnameResolverFails() {
        let address = VLC2SSMachineAddress.make { _, _ in -1 }

        XCTAssertEqual(address, "unavailable")
    }
}
