import XCTest
@testable import VLC2SSGUICore

final class RendererInventoryTests: XCTestCase {
    func testMissingRendererRootKeepsBuiltInEntry() {
        let missingRoot = FileManager.default.temporaryDirectory
            .appendingPathComponent("vlc2ssgui-missing-\(UUID().uuidString)")
        let result = RendererInventory(rendererRoot: missingRoot).load()

        XCTAssertEqual(result.entries.map(\.id), ["equal_mono_31"])
        XCTAssertNotNil(result.error)
    }

    func testRendererInventoryParsesAndSortsPackagedJson() throws {
        let root = FileManager.default.temporaryDirectory
            .appendingPathComponent("vlc2ssgui-renderers-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: root) }

        try writeRenderer(root: root, id: "5_1", displayName: "5.1", family: "dolby", channels: 6)
        try writeRenderer(root: root, id: "stereo_2_0", displayName: "Stereo", family: "stereo", channels: 2)

        let result = RendererInventory(rendererRoot: root).load()

        XCTAssertNil(result.error)
        XCTAssertEqual(result.entries.map(\.id), ["equal_mono_31", "stereo_2_0", "5_1"])
        XCTAssertEqual(result.entries.first { $0.id == "stereo_2_0" }?.channelCount, 2)
        XCTAssertEqual(result.entries.first { $0.id == "5_1" }?.outputCount, 31)
        XCTAssertEqual(result.entries.first { $0.id == "5_1" }?.lfeOutputIndex, 30)
    }

    func testActualRepoRendererInventoryIncludesStereoAndFiveOneWhenRootIsDiscoverable() throws {
        guard let rendererRoot = AppPaths.defaultRendererRoot else {
            throw XCTSkip("repo renderer root was not discoverable")
        }

        let result = RendererInventory(rendererRoot: rendererRoot).load()

        XCTAssertNil(result.error)
        XCTAssertTrue(result.entries.contains { $0.id == "equal_mono_31" })
        XCTAssertTrue(result.entries.contains { $0.id == "stereo_2_0" && $0.channelCount == 2 })
        XCTAssertTrue(result.entries.contains { $0.id == "5_1" && $0.channelCount == 6 })
    }

    private func writeRenderer(
        root: URL,
        id: String,
        displayName: String,
        family: String,
        channels: Int
    ) throws {
        let directory = root.appendingPathComponent(id)
        try FileManager.default.createDirectory(at: directory, withIntermediateDirectories: true)
        let json = """
        {
          "schemaVersion": 1,
          "layout": "\(id)",
          "displayName": "\(displayName)",
          "family": "\(family)",
          "channelCount": \(channels),
          "sphereTarget": { "id": "fey-30.1", "speakersRef": "sphere-fey-30.1.json" },
          "kernel": { "outputCount": 31, "lfeOutputIndex": 30 }
        }
        """
        try json.write(to: directory.appendingPathComponent("\(id).renderer.json"), atomically: true, encoding: .utf8)
    }
}
