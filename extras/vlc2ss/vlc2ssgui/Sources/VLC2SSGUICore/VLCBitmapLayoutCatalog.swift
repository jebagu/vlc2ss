import Foundation

public struct VLCBitmapLayout: Equatable, Identifiable {
    public let name: String
    public let rendererAliases: [String]

    public var id: String { name }

    public init(name: String, rendererAliases: [String] = []) {
        self.name = name
        self.rendererAliases = rendererAliases
    }
}

public enum VLCBitmapLayoutCatalog {
    public static let layouts: [VLCBitmapLayout] = [
        VLCBitmapLayout(
            name: "Mono",
            rendererAliases: ["vlc_mono", "vlc_mono_left", "vlc_mono_right"]
        ),
        VLCBitmapLayout(name: "Stereo"),
        VLCBitmapLayout(name: "3F"),
        VLCBitmapLayout(name: "2F1R"),
        VLCBitmapLayout(name: "3F1R"),
        VLCBitmapLayout(name: "2F2R"),
        VLCBitmapLayout(name: "2F2M"),
        VLCBitmapLayout(name: "3F2R"),
        VLCBitmapLayout(name: "3F2M"),
        VLCBitmapLayout(name: "Mono/LFE"),
        VLCBitmapLayout(name: "Stereo/LFE"),
        VLCBitmapLayout(name: "3F/LFE"),
        VLCBitmapLayout(name: "2F1R/LFE"),
        VLCBitmapLayout(name: "3F1R/LFE"),
        VLCBitmapLayout(name: "2F2R/LFE"),
        VLCBitmapLayout(name: "2F2M/LFE"),
        VLCBitmapLayout(name: "3F2R/LFE"),
        VLCBitmapLayout(name: "3F3R/LFE"),
        VLCBitmapLayout(name: "3F2M/LFE"),
        VLCBitmapLayout(name: "2F2M2R"),
        VLCBitmapLayout(name: "3F2M2R"),
        VLCBitmapLayout(name: "3F2M2R/LFE"),
        VLCBitmapLayout(name: "3F2M1R/LFE"),
        VLCBitmapLayout(name: "3F2M3R/LFE")
    ]

    public static let names: [String] = layouts.map(\.name)
}

public struct VLCLayoutDiagnosticsItem: Equatable, Identifiable {
    public let name: String
    public let isActive: Bool
    public let rendererAliases: [String]

    public var id: String { name }
}

public struct VLCLayoutDiagnosticsModel: Equatable {
    public let activeLayoutName: String?
    public let items: [VLCLayoutDiagnosticsItem]

    public init(snapshot: TelemetrySnapshot) {
        let active = Self.normalizedLayoutName(snapshot.inputLayoutName)
        activeLayoutName = active
        items = VLCBitmapLayoutCatalog.layouts.map { layout in
            VLCLayoutDiagnosticsItem(
                name: layout.name,
                isActive: layout.name == active,
                rendererAliases: layout.rendererAliases
            )
        }
    }

    private static func normalizedLayoutName(_ rawValue: String) -> String? {
        let trimmed = rawValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, trimmed != "Unknown-chan-mask" else {
            return nil
        }

        let candidate: String
        if trimmed.hasPrefix("Ambisonics->") {
            candidate = String(trimmed.dropFirst("Ambisonics->".count))
        } else {
            candidate = trimmed
        }

        return VLCBitmapLayoutCatalog.names.contains(candidate) ? candidate : nil
    }
}
