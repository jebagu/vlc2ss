import XCTest
@testable import VLC2SSGUICore

final class DiagnosticsDisplayModelTests: XCTestCase {
    func testVLCBitmapLayoutCatalogContainsVisibleLayoutsInCanonicalOrder() {
        XCTAssertEqual(VLCBitmapLayoutCatalog.names, [
            "Mono",
            "Stereo",
            "3F",
            "2F1R",
            "3F1R",
            "2F2R",
            "2F2M",
            "3F2R",
            "3F2M",
            "Mono/LFE",
            "Stereo/LFE",
            "3F/LFE",
            "2F1R/LFE",
            "3F1R/LFE",
            "2F2R/LFE",
            "2F2M/LFE",
            "3F2R/LFE",
            "3F3R/LFE",
            "3F2M/LFE",
            "2F2M2R",
            "3F2M2R",
            "3F2M2R/LFE",
            "3F2M1R/LFE",
            "3F2M3R/LFE"
        ])
        XCTAssertEqual(VLCBitmapLayoutCatalog.layouts.first?.rendererAliases, [
            "vlc_mono",
            "vlc_mono_left",
            "vlc_mono_right"
        ])
    }

    func testVLCLayoutDiagnosticsModelMarksActiveLayoutOnly() {
        let model = VLCLayoutDiagnosticsModel(snapshot: TelemetrySnapshot(inputLayoutName: "3F2M/LFE"))

        XCTAssertEqual(model.activeLayoutName, "3F2M/LFE")
        XCTAssertEqual(model.items.filter(\.isActive).map(\.name), ["3F2M/LFE"])
    }

    func testVLCLayoutDiagnosticsModelMapsAmbisonicsConversionSuffix() {
        let model = VLCLayoutDiagnosticsModel(snapshot: TelemetrySnapshot(inputLayoutName: "Ambisonics->3F2M2R/LFE"))

        XCTAssertEqual(model.activeLayoutName, "3F2M2R/LFE")
        XCTAssertEqual(model.items.filter(\.isActive).map(\.name), ["3F2M2R/LFE"])
    }

    func testVLCLayoutDiagnosticsModelLeavesUnavailableLayoutsInactive() {
        for inputLayoutName in ["", "Unknown-chan-mask", "not-a-vlc-layout"] {
            let model = VLCLayoutDiagnosticsModel(snapshot: TelemetrySnapshot(inputLayoutName: inputLayoutName))

            XCTAssertNil(model.activeLayoutName)
            XCTAssertTrue(model.items.allSatisfy { !$0.isActive })
        }
    }

    func testVLCLayoutDiagnosticsModelIgnoresFastTelemetryCounters() {
        let current = VLCLayoutDiagnosticsModel(snapshot: TelemetrySnapshot(
            status: .active,
            sequence: 1,
            inputLayoutName: "Stereo",
            renderedFrames: 480,
            timingReportCount: 1
        ))
        let next = VLCLayoutDiagnosticsModel(snapshot: TelemetrySnapshot(
            status: .active,
            sequence: 2,
            inputLayoutName: "Stereo",
            renderedFrames: 960,
            timingReportCount: 2
        ))

        XCTAssertEqual(current, next)
    }

    func testOverviewModelDoesNotBuildFullDiagnosticsBundle() {
        let snapshot = TelemetrySnapshot(
            status: .active,
            sequence: 1,
            providerID: "provider-a",
            writerPID: 123,
            inputLayoutName: "Stereo",
            sampleRate: 48_000,
            inputChannelCount: 2,
            outputChannelCount: 31,
            renderedFrames: 512
        )

        let overview = DiagnosticsOverviewModel(
            snapshot: snapshot,
            appName: "VLC2SSGUI-Test",
            machineAddress: "test.local",
            guiPID: 456,
            buildDisplay: "1 (2)",
            shortBuildHashDisplay: "abc123"
        )

        XCTAssertTrue(overview.transportIsActive)
        XCTAssertFalse(overview.lastErrorIsWarning)
        XCTAssertEqual(overview.facts.first, DiagnosticsFact(label: "App", value: "VLC2SSGUI-Test"))
        XCTAssertTrue(overview.facts.contains(DiagnosticsFact(label: "Audio", value: "2 in -> 31 out @ 48000 Hz")))
        XCTAssertFalse(overview.facts.contains { $0.label == "Renderer Inventory" || $0.value.contains("renderer_count") })
        XCTAssertEqual(DiagnosticsBundleService.notPreparedText, "Diagnostics bundle not prepared.")
    }

    func testOverviewModelIgnoresFastTelemetryCounters() {
        let current = DiagnosticsOverviewModel(
            snapshot: TelemetrySnapshot(
                status: .active,
                sequence: 1,
                providerID: "provider-a",
                writerPID: 123,
                inputLayoutName: "Stereo",
                sampleRate: 48_000,
                inputChannelCount: 2,
                outputChannelCount: 31,
                renderedFrames: 480,
                timingReportCount: 1
            ),
            appName: "VLC2SSGUI-Test",
            machineAddress: "test.local",
            guiPID: 456,
            buildDisplay: "1 (2)",
            shortBuildHashDisplay: "abc123"
        )
        let next = DiagnosticsOverviewModel(
            snapshot: TelemetrySnapshot(
                status: .active,
                sequence: 2,
                providerID: "provider-a",
                writerPID: 123,
                inputLayoutName: "Stereo",
                sampleRate: 48_000,
                inputChannelCount: 2,
                outputChannelCount: 31,
                renderedFrames: 960,
                timingReportCount: 2
            ),
            appName: "VLC2SSGUI-Test",
            machineAddress: "test.local",
            guiPID: 456,
            buildDisplay: "1 (2)",
            shortBuildHashDisplay: "abc123"
        )

        XCTAssertEqual(current, next)
    }

    func testLogReaderFiltersAndBoundsWarningsAndErrors() {
        let text = (0..<50).map { index in
            if index % 10 == 0 {
                return "[2026-06-10] [ERROR] [test] error \(index)"
            }
            if index % 7 == 0 {
                return "[2026-06-10] [WARNING] [test] warning \(index)"
            }
            return "[2026-06-10] [INFO] [test] info \(index)"
        }
        .joined(separator: "\n")

        let lines = DiagnosticsLogReader.warningAndErrorLines(from: text, maxLines: 4)

        XCTAssertEqual(lines.count, 4)
        XCTAssertTrue(lines.allSatisfy { $0.contains("[WARNING]") || $0.contains("[ERROR]") })
        XCTAssertEqual(lines.last, "[2026-06-10] [WARNING] [test] warning 49")
        XCTAssertTrue(DiagnosticsLogReader.warningAndErrorLines(from: text, maxLines: 0).isEmpty)
    }

    func testDiagnosticsBundleGenerationIsExplicitAndIncludesLargeInventory() {
        let entries = (0..<64).map { index in
            RendererEntry(
                id: "renderer-\(index)",
                displayName: "Renderer \(index)",
                family: "test",
                channelCount: 2,
                outputCount: 31,
                lfeOutputIndex: 30,
                targetTopology: "fey-30.1",
                path: "/tmp/renderer-\(index).json",
                isBuiltIn: false,
                validationState: .valid
            )
        }
        let inventory = RendererInventoryResult(
            rendererRoot: "/tmp/renderers",
            entries: entries,
            error: nil,
            loadedAt: Date(timeIntervalSince1970: 0)
        )
        let context = DiagnosticsBundleContext(
            snapshot: TelemetrySnapshot(
                status: .active,
                providerID: "provider-a",
                rendererID: "equal_mono_31",
                backendName: "file",
                inputLayoutName: "Stereo",
                sampleRate: 48_000,
                inputChannelCount: 2,
                outputChannelCount: 31
            ),
            inventory: inventory,
            activeProfile: .standard,
            activeProfilePath: "/tmp/profile.json",
            appName: "VLC2SSGUI-Test",
            appVersion: "test",
            appBuild: "1",
            appBuildHash: "abc123",
            machineAddress: "test.local",
            guiPID: 789,
            sourceSummary: "Stereo source",
            audioSummary: "2 in -> 31 out @ 48000 Hz",
            logFilePath: "/tmp/VLC2SSGUI.log"
        )

        let text = DiagnosticsBundleService.makeBundle(context: context)

        XCTAssertTrue(text.contains("VLC2SSGUI Diagnostics"))
        XCTAssertTrue(text.contains("renderer_count: 64"))
        XCTAssertTrue(text.contains("renderer: renderer-63"))
        XCTAssertTrue(text.contains("log_file: /tmp/VLC2SSGUI.log"))
    }
}
