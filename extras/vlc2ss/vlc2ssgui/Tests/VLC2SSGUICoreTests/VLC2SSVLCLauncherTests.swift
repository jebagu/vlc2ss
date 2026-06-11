import XCTest
@testable import VLC2SSGUICore

final class VLC2SSVLCLauncherTests: XCTestCase {
    private let expectedSafeAttachLaunchArguments = [
        "--aout=vlc2ss",
        "--vlc2ss-output=coreaudio",
        "--vlc2ss-enable-coreaudio-output",
        "--vlc2ss-enable-physical-monitor-output",
    ]
    private let expectedPhysicalCoreAudioLaunchArguments = [
        "--aout=vlc2ss",
        "--vlc2ss-output=coreaudio",
        "--vlc2ss-enable-coreaudio-output",
        "--vlc2ss-enable-physical-monitor-output",
    ]

    func testDiscoverReturnsUnavailableWhenNoCandidateExists() throws {
        let root = try makeTemporaryDirectory()
        let launcher = VLC2SSVLCLauncher(
            environment: [:],
            appSupportDirectory: root.appendingPathComponent("support"),
            defaultAppBundleExecutableURL: nil,
            repoRoot: root,
            versionProbe: { _ in "VLC media player 3.0.23" },
            processLauncher: { _ in 123 }
        )

        XCTAssertEqual(launcher.discover(), .unavailable("VLC 3.0.23 package missing"))
    }

    func testStagedPrefixWithoutPluginIsRejected() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: false)
        let launcher = VLC2SSVLCLauncher(
            environment: [VLC2SSVLCLauncher.executableEnvironmentKey: executable.path],
            appSupportDirectory: root.appendingPathComponent("support"),
            defaultAppBundleExecutableURL: nil,
            repoRoot: nil,
            versionProbe: { _ in "VLC media player 3.0.23" },
            processLauncher: { _ in 123 }
        )

        XCTAssertNil(launcher.validate(executableURL: executable))
        XCTAssertEqual(launcher.discover(), .unavailable("VLC 3.0.23 package missing"))
    }

    func testStagedPrefixWithPluginRendererAndStableVersionIsReady() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)
        let launcher = VLC2SSVLCLauncher(
            environment: [VLC2SSVLCLauncher.executableEnvironmentKey: executable.path],
            appSupportDirectory: root.appendingPathComponent("support"),
            defaultAppBundleExecutableURL: nil,
            repoRoot: nil,
            versionProbe: { _ in "VLC media player 3.0.23 Vetinari" },
            processLauncher: { _ in 123 }
        )

        guard case .ready(let target) = launcher.discover() else {
            return XCTFail("Expected ready launcher state.")
        }
        XCTAssertEqual(target.executableURL, executable)
        XCTAssertEqual(target.kind, .stagedPrefix)
        XCTAssertEqual(target.pluginPath, executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path)
        XCTAssertEqual(target.dataPath, executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path)
        XCTAssertEqual(target.launchEnvironment["VLC_PLUGIN_PATH"], target.pluginPath)
        XCTAssertEqual(target.launchEnvironment["VLC_DATA_PATH"], target.dataPath)
        XCTAssertEqual(target.outputMode, .safeAttach)
        XCTAssertEqual(target.launchArguments, expectedSafeAttachLaunchArguments)
    }

    func testPristineAppBundleWithExternalPluginOverlayIsReady() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeInstalledAppBundle(root: root, includePlugin: false, includeRenderer: false)
        let overlay = try makeExternalPluginOverlay(root: root.appendingPathComponent("overlay"))
        let launcher = VLC2SSVLCLauncher(
            environment: [
                VLC2SSVLCLauncher.executableEnvironmentKey: executable.path,
                VLC2SSVLCLauncher.pluginPathEnvironmentKey: overlay.plugin.path,
                VLC2SSVLCLauncher.dataPathEnvironmentKey: overlay.data.path,
                VLC2SSVLCLauncher.helperPathEnvironmentKey: overlay.helper.path,
            ],
            appSupportDirectory: root.appendingPathComponent("support"),
            defaultAppBundleExecutableURL: executable,
            repoRoot: nil,
            versionProbe: { _ in nil },
            processLauncher: { _ in 123 }
        )

        guard case .ready(let target) = launcher.discover() else {
            return XCTFail("Expected ready launcher state.")
        }
        XCTAssertEqual(target.executableURL, executable)
        XCTAssertEqual(target.kind, .externalPluginOverlay)
        XCTAssertEqual(target.pluginPath, overlay.plugin.path)
        XCTAssertEqual(target.dataPath, overlay.data.path)
        XCTAssertEqual(target.helperPath, overlay.helper.path)
        XCTAssertEqual(target.launchEnvironment["VLC_PLUGIN_PATH"], overlay.plugin.path)
        XCTAssertEqual(target.launchEnvironment["VLC_DATA_PATH"], overlay.data.path)
        XCTAssertEqual(target.launchEnvironment["VLC2SS_TELEMETRY_HELPER"], overlay.helper.path)
        XCTAssertEqual(target.outputMode, .safeAttach)
        XCTAssertEqual(target.launchArguments, expectedSafeAttachLaunchArguments)
    }

    func testPluginPayloadInsideInstalledAppBundleIsRejected() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeInstalledAppBundle(root: root, includePlugin: true, includeRenderer: false)
        let overlay = try makeExternalPluginOverlay(root: root.appendingPathComponent("overlay"))
        let launcher = VLC2SSVLCLauncher(
            environment: [
                VLC2SSVLCLauncher.executableEnvironmentKey: executable.path,
                VLC2SSVLCLauncher.pluginPathEnvironmentKey: overlay.plugin.path,
                VLC2SSVLCLauncher.dataPathEnvironmentKey: overlay.data.path,
            ],
            appSupportDirectory: root.appendingPathComponent("support"),
            defaultAppBundleExecutableURL: executable,
            repoRoot: nil,
            versionProbe: { _ in nil },
            processLauncher: { _ in 123 }
        )

        XCTAssertNil(launcher.validate(executableURL: executable))
        XCTAssertEqual(launcher.discover(), .unavailable("VLC 3.0.23 package missing"))
    }

    func testConfiguredAppSupportCandidateOverridesDefaultInstalledAppBundle() throws {
        let root = try makeTemporaryDirectory()
        let support = root.appendingPathComponent("support")
        let stagedExecutable = try makeStagedPrefix(
            root: root.appendingPathComponent("staged"),
            includePlugin: true
        )
        let installedExecutable = try makeInstalledAppBundle(
            root: root.appendingPathComponent("installed"),
            includePlugin: false,
            includeRenderer: false
        )
        let executableFile = support.appendingPathComponent("vlc-executable-path.txt")
        try FileManager.default.createDirectory(at: support, withIntermediateDirectories: true)
        try "\(stagedExecutable.path)\n".write(to: executableFile, atomically: true, encoding: .utf8)

        let launcher = VLC2SSVLCLauncher(
            environment: [:],
            appSupportDirectory: support,
            defaultAppBundleExecutableURL: installedExecutable,
            repoRoot: nil,
            versionProbe: { _ in "VLC media player 3.0.23 Vetinari" },
            processLauncher: { _ in 123 }
        )

        guard case .ready(let target) = launcher.discover() else {
            return XCTFail("Expected ready launcher state.")
        }
        XCTAssertEqual(target.executableURL, stagedExecutable)
        XCTAssertEqual(target.kind, .stagedPrefix)
    }

    func testEnvironmentCandidateOverridesDefaultInstalledAppBundle() throws {
        let root = try makeTemporaryDirectory()
        let stagedExecutable = try makeStagedPrefix(
            root: root.appendingPathComponent("staged"),
            includePlugin: true
        )
        let installedExecutable = try makeInstalledAppBundle(
            root: root.appendingPathComponent("installed"),
            includePlugin: false,
            includeRenderer: false
        )
        let launcher = VLC2SSVLCLauncher(
            environment: [VLC2SSVLCLauncher.executableEnvironmentKey: stagedExecutable.path],
            appSupportDirectory: root.appendingPathComponent("support"),
            defaultAppBundleExecutableURL: installedExecutable,
            repoRoot: nil,
            versionProbe: { _ in "VLC media player 3.0.23 Vetinari" },
            processLauncher: { _ in 123 }
        )

        guard case .ready(let target) = launcher.discover() else {
            return XCTFail("Expected ready launcher state.")
        }
        XCTAssertEqual(target.executableURL, stagedExecutable)
        XCTAssertEqual(target.kind, .stagedPrefix)
    }

    func testLaunchReturnsRunningPIDAndPath() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)
        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path,
            helperPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("bin/vlc2ss-telemetry-dump").path
        )
        let launcher = VLC2SSVLCLauncher(
            appSupportDirectory: root.appendingPathComponent("support"),
            repoRoot: nil,
            processLauncher: { launchedTarget in
                XCTAssertEqual(launchedTarget.outputMode, .safeAttach)
                XCTAssertEqual(launchedTarget.launchArguments, self.expectedSafeAttachLaunchArguments)
                return 456
            }
        )

        XCTAssertEqual(launcher.launch(target), .running(pid: 456, path: executable.path))
    }

    func testLaunchWithOutputModePassesRequestedModeToProcessLauncher() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)
        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path,
            helperPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("bin/vlc2ss-telemetry-dump").path
        )
        let launcher = VLC2SSVLCLauncher(
            appSupportDirectory: root.appendingPathComponent("support"),
            repoRoot: nil,
            processLauncher: { launchedTarget in
                XCTAssertEqual(launchedTarget.outputMode, .physicalCoreAudio)
                XCTAssertEqual(launchedTarget.launchArguments, self.expectedPhysicalCoreAudioLaunchArguments)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC_PLUGIN_PATH"], target.pluginPath)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC_DATA_PATH"], target.dataPath)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC2SS_TELEMETRY_HELPER"], target.helperPath)
                return 789
            }
        )

        XCTAssertEqual(
            launcher.launch(target, outputMode: .physicalCoreAudio),
            .running(pid: 789, path: executable.path)
        )
        XCTAssertEqual(target.outputMode, .safeAttach)
    }

    func testLaunchWithRejectedProbeDecisionKeepsSafeAttachModeAndEnvironment() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)
        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path,
            helperPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("bin/vlc2ss-telemetry-dump").path
        )
        let decision = VLC2SSPhysicalOutputProbeDecision.rejected("probe failed")
        let launcher = VLC2SSVLCLauncher(
            appSupportDirectory: root.appendingPathComponent("support"),
            repoRoot: nil,
            processLauncher: { launchedTarget in
                XCTAssertEqual(launchedTarget.outputMode, .safeAttach)
                XCTAssertEqual(launchedTarget.launchArguments, self.expectedSafeAttachLaunchArguments)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC_PLUGIN_PATH"], target.pluginPath)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC_DATA_PATH"], target.dataPath)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC2SS_TELEMETRY_HELPER"], target.helperPath)
                return 790
            }
        )

        XCTAssertEqual(
            launcher.launch(target, outputMode: decision.outputMode),
            .running(pid: 790, path: executable.path)
        )
        XCTAssertEqual(target.outputMode, .safeAttach)
    }

    func testLaunchWithApprovedProbeDecisionUsesPhysicalCoreAudioModeAndEnvironment() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)
        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path,
            helperPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("bin/vlc2ss-telemetry-dump").path
        )
        let decision = VLC2SSPhysicalOutputProbeDecision.approved()
        let launcher = VLC2SSVLCLauncher(
            appSupportDirectory: root.appendingPathComponent("support"),
            repoRoot: nil,
            processLauncher: { launchedTarget in
                XCTAssertEqual(launchedTarget.outputMode, .physicalCoreAudio)
                XCTAssertEqual(launchedTarget.launchArguments, self.expectedPhysicalCoreAudioLaunchArguments)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC_PLUGIN_PATH"], target.pluginPath)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC_DATA_PATH"], target.dataPath)
                XCTAssertEqual(launchedTarget.launchEnvironment["VLC2SS_TELEMETRY_HELPER"], target.helperPath)
                return 791
            }
        )

        XCTAssertEqual(
            launcher.launch(target, outputMode: decision.outputMode),
            .running(pid: 791, path: executable.path)
        )
        XCTAssertEqual(target.outputMode, .safeAttach)
    }

    func testOutputModeLaunchArgumentsSeparateSafeAttachAndPhysicalCoreAudio() {
        XCTAssertEqual(
            VLC2SSOutputMode.launchArguments(for: .safeAttach),
            expectedSafeAttachLaunchArguments
        )
        XCTAssertEqual(
            VLC2SSOutputMode.launchArguments(for: .physicalCoreAudio),
            expectedPhysicalCoreAudioLaunchArguments
        )
    }

    func testLaunchTargetDefaultsToSafeAttachMode() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)

        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path
        )

        XCTAssertEqual(target.outputMode, .safeAttach)
        XCTAssertEqual(target.launchArguments, expectedSafeAttachLaunchArguments)
    }

    func testLaunchTargetWithOutputModePreservesTargetMetadataAndEnvironment() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)
        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path,
            helperPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("bin/vlc2ss-telemetry-dump").path
        )

        let physicalTarget = target.withOutputMode(.physicalCoreAudio)

        XCTAssertEqual(physicalTarget.executableURL, target.executableURL)
        XCTAssertEqual(physicalTarget.kind, target.kind)
        XCTAssertEqual(physicalTarget.versionLabel, target.versionLabel)
        XCTAssertEqual(physicalTarget.pluginPath, target.pluginPath)
        XCTAssertEqual(physicalTarget.dataPath, target.dataPath)
        XCTAssertEqual(physicalTarget.helperPath, target.helperPath)
        XCTAssertEqual(physicalTarget.launchEnvironment, target.launchEnvironment)
        XCTAssertEqual(physicalTarget.outputMode, .physicalCoreAudio)
        XCTAssertEqual(physicalTarget.launchArguments, expectedPhysicalCoreAudioLaunchArguments)
        XCTAssertEqual(target.outputMode, .safeAttach)
    }

    func testLaunchTargetUsesPhysicalCoreAudioModeArguments() throws {
        let root = try makeTemporaryDirectory()
        let executable = try makeStagedPrefix(root: root, includePlugin: true)

        let target = VLC2SSVLCLaunchTarget(
            executableURL: executable,
            kind: .stagedPrefix,
            versionLabel: "VLC 3.0.23",
            pluginPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("lib/vlc/plugins").path,
            dataPath: executable.deletingLastPathComponent().deletingLastPathComponent().appendingPathComponent("share/vlc").path,
            outputMode: .physicalCoreAudio
        )

        XCTAssertEqual(target.outputMode, .physicalCoreAudio)
        XCTAssertEqual(target.launchArguments, expectedPhysicalCoreAudioLaunchArguments)
    }

    private func makeTemporaryDirectory() throws -> URL {
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent("vlc2ss-launcher-tests-\(UUID().uuidString)", isDirectory: true)
        try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        return url
    }

    private func makeStagedPrefix(root: URL, includePlugin: Bool) throws -> URL {
        let prefix = root.appendingPathComponent("stage/opt/vlc2ss", isDirectory: true)
        let executable = prefix.appendingPathComponent("bin/vlc", isDirectory: false)
        let helper = prefix.appendingPathComponent("bin/vlc2ss-telemetry-dump", isDirectory: false)
        let plugin = prefix.appendingPathComponent("lib/vlc/plugins/audio_output/libvlc2ss_plugin.dylib")
        let renderer = prefix.appendingPathComponent("share/vlc/vlc2ss/renderers/stereo_2_0.json")

        try FileManager.default.createDirectory(at: executable.deletingLastPathComponent(), withIntermediateDirectories: true)
        try "#!/bin/sh\n".write(to: executable, atomically: true, encoding: .utf8)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: executable.path)
        try "#!/bin/sh\n".write(to: helper, atomically: true, encoding: .utf8)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: helper.path)

        try FileManager.default.createDirectory(at: renderer.deletingLastPathComponent(), withIntermediateDirectories: true)
        try "{}\n".write(to: renderer, atomically: true, encoding: .utf8)

        if includePlugin {
            try FileManager.default.createDirectory(at: plugin.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data().write(to: plugin)
        }

        return executable
    }

    private func makeExternalPluginOverlay(root: URL) throws -> (plugin: URL, data: URL, helper: URL) {
        let plugin = root.appendingPathComponent("plugins", isDirectory: true)
        let data = root.appendingPathComponent("share", isDirectory: true)
        let helper = root.appendingPathComponent("bin/vlc2ss-telemetry-dump", isDirectory: false)
        let pluginFile = plugin.appendingPathComponent("libvlc2ss_plugin.dylib")
        let renderer = data.appendingPathComponent("vlc2ss/renderers/stereo_2_0.json")

        try FileManager.default.createDirectory(at: plugin, withIntermediateDirectories: true)
        try Data().write(to: pluginFile)
        try FileManager.default.createDirectory(at: renderer.deletingLastPathComponent(), withIntermediateDirectories: true)
        try "{}\n".write(to: renderer, atomically: true, encoding: .utf8)
        try FileManager.default.createDirectory(at: helper.deletingLastPathComponent(), withIntermediateDirectories: true)
        try "#!/bin/sh\n".write(to: helper, atomically: true, encoding: .utf8)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: helper.path)
        return (plugin, data, helper)
    }

    private func makeInstalledAppBundle(root: URL, includePlugin: Bool, includeRenderer: Bool) throws -> URL {
        let app = root.appendingPathComponent("VLC.app", isDirectory: true)
        let executable = app.appendingPathComponent("Contents/MacOS/VLC", isDirectory: false)
        let plugin = app.appendingPathComponent("Contents/MacOS/plugins/libvlc2ss_plugin.dylib")
        let renderer = app.appendingPathComponent("Contents/MacOS/share/vlc2ss/renderers/stereo_2_0/stereo_2_0.renderer.json")
        let info = app.appendingPathComponent("Contents/Info.plist")

        try FileManager.default.createDirectory(at: executable.deletingLastPathComponent(), withIntermediateDirectories: true)
        try "#!/bin/sh\n".write(to: executable, atomically: true, encoding: .utf8)
        try FileManager.default.setAttributes([.posixPermissions: 0o755], ofItemAtPath: executable.path)

        let infoPlist = """
        <?xml version="1.0" encoding="UTF-8"?>
        <!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
        <plist version="1.0">
        <dict>
            <key>CFBundleShortVersionString</key>
            <string>3.0.23</string>
        </dict>
        </plist>
        """
        try infoPlist.write(to: info, atomically: true, encoding: .utf8)

        if includePlugin {
            try FileManager.default.createDirectory(at: plugin.deletingLastPathComponent(), withIntermediateDirectories: true)
            try Data().write(to: plugin)
        }

        if includeRenderer {
            try FileManager.default.createDirectory(at: renderer.deletingLastPathComponent(), withIntermediateDirectories: true)
            try "{}\n".write(to: renderer, atomically: true, encoding: .utf8)
        }

        return executable
    }
}
