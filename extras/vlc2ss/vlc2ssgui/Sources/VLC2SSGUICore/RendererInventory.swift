import Foundation

public enum RendererValidationState: Equatable {
    case valid
    case warning(String)
    case invalid(String)

    public var displayName: String {
        switch self {
        case .valid:
            return "valid"
        case .warning(let message):
            return "warning: \(message)"
        case .invalid(let message):
            return "invalid: \(message)"
        }
    }
}

public struct RendererEntry: Identifiable, Equatable {
    public let id: String
    public let displayName: String
    public let family: String
    public let channelCount: Int?
    public let outputCount: Int?
    public let lfeOutputIndex: Int?
    public let targetTopology: String?
    public let path: String?
    public let isBuiltIn: Bool
    public let validationState: RendererValidationState
}

public struct RendererInventoryResult: Equatable {
    public let rendererRoot: String
    public let entries: [RendererEntry]
    public let error: String?
    public let loadedAt: Date

    public static var empty: RendererInventoryResult {
        RendererInventoryResult(rendererRoot: "unavailable", entries: [], error: nil, loadedAt: Date())
    }
}

public struct RendererInventory {
    public let rendererRoot: URL?

    public init(rendererRoot: URL? = AppPaths.defaultRendererRoot) {
        self.rendererRoot = rendererRoot
    }

    public func load() -> RendererInventoryResult {
        guard let rendererRoot else {
            return RendererInventoryResult(
                rendererRoot: "unavailable",
                entries: [Self.builtInEqualMono],
                error: "renderer root could not be located",
                loadedAt: Date()
            )
        }

        var isDirectory: ObjCBool = false
        guard FileManager.default.fileExists(atPath: rendererRoot.path, isDirectory: &isDirectory), isDirectory.boolValue else {
            return RendererInventoryResult(
                rendererRoot: rendererRoot.path,
                entries: [Self.builtInEqualMono],
                error: "renderer root is missing",
                loadedAt: Date()
            )
        }

        do {
            let children = try FileManager.default.contentsOfDirectory(
                at: rendererRoot,
                includingPropertiesForKeys: [.isDirectoryKey],
                options: [.skipsHiddenFiles]
            )
            let jsonEntries = children.compactMap { url -> RendererEntry? in
                guard (try? url.resourceValues(forKeys: [.isDirectoryKey]).isDirectory) == true else {
                    return nil
                }
                let rendererID = url.lastPathComponent
                let jsonURL = url.appendingPathComponent("\(rendererID).renderer.json")
                guard FileManager.default.fileExists(atPath: jsonURL.path) else {
                    return nil
                }
                return Self.parseRenderer(jsonURL: jsonURL, fallbackID: rendererID)
            }
            let entries = ([Self.builtInEqualMono] + jsonEntries).sorted(by: Self.sortEntries)
            return RendererInventoryResult(rendererRoot: rendererRoot.path, entries: entries, error: nil, loadedAt: Date())
        } catch {
            return RendererInventoryResult(
                rendererRoot: rendererRoot.path,
                entries: [Self.builtInEqualMono],
                error: error.localizedDescription,
                loadedAt: Date()
            )
        }
    }

    private static let builtInEqualMono = RendererEntry(
        id: "equal_mono_31",
        displayName: "All Mono 31",
        family: "built-in",
        channelCount: nil,
        outputCount: 31,
        lfeOutputIndex: 30,
        targetTopology: "fey-30.1",
        path: nil,
        isBuiltIn: true,
        validationState: .valid
    )

    private static func parseRenderer(jsonURL: URL, fallbackID: String) -> RendererEntry {
        do {
            let data = try Data(contentsOf: jsonURL)
            let spec = try JSONDecoder().decode(RendererSpec.self, from: data)
            let rendererID = spec.layout ?? fallbackID
            let outputCount = spec.kernel?.outputCount
            let lfeOutputIndex = spec.kernel?.lfeOutputIndex
            return RendererEntry(
                id: rendererID,
                displayName: spec.displayName ?? rendererID,
                family: spec.family ?? "unknown",
                channelCount: spec.channelCount,
                outputCount: outputCount,
                lfeOutputIndex: lfeOutputIndex,
                targetTopology: spec.sphereTarget?.id ?? spec.sphereTarget?.speakersRef,
                path: jsonURL.path,
                isBuiltIn: false,
                validationState: validationState(channelCount: spec.channelCount, outputCount: outputCount, lfeOutputIndex: lfeOutputIndex)
            )
        } catch {
            return RendererEntry(
                id: fallbackID,
                displayName: fallbackID,
                family: "unknown",
                channelCount: nil,
                outputCount: nil,
                lfeOutputIndex: nil,
                targetTopology: nil,
                path: jsonURL.path,
                isBuiltIn: false,
                validationState: .invalid(error.localizedDescription)
            )
        }
    }

    private static func validationState(channelCount: Int?, outputCount: Int?, lfeOutputIndex: Int?) -> RendererValidationState {
        guard channelCount != nil else {
            return .invalid("missing channelCount")
        }
        guard outputCount == 31 else {
            return .warning("outputCount is \(outputCount.map(String.init) ?? "missing")")
        }
        guard lfeOutputIndex == 30 else {
            return .warning("lfeOutputIndex is \(lfeOutputIndex.map(String.init) ?? "missing")")
        }
        return .valid
    }

    private static func sortEntries(_ lhs: RendererEntry, _ rhs: RendererEntry) -> Bool {
        if lhs.isBuiltIn != rhs.isBuiltIn {
            return lhs.isBuiltIn
        }
        let order = [
            "mono_1_0", "stereo_2_0", "binaural_2_0_narrow", "quad_4_0",
            "5_1", "5_1_2", "5_1_4", "7_1", "7_1_2", "7_1_4",
            "9_1_4", "9_1_6"
        ]
        let lhsOrder = order.firstIndex(of: lhs.id) ?? Int.max
        let rhsOrder = order.firstIndex(of: rhs.id) ?? Int.max
        if lhsOrder != rhsOrder {
            return lhsOrder < rhsOrder
        }
        return lhs.id.localizedStandardCompare(rhs.id) == .orderedAscending
    }
}

private struct RendererSpec: Decodable {
    let layout: String?
    let displayName: String?
    let family: String?
    let channelCount: Int?
    let kernel: KernelSpec?
    let sphereTarget: SphereTargetSpec?
}

private struct KernelSpec: Decodable {
    let outputCount: Int?
    let lfeOutputIndex: Int?
}

private struct SphereTargetSpec: Decodable {
    let id: String?
    let speakersRef: String?
}
