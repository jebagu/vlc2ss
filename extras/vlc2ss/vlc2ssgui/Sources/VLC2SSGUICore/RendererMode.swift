import Foundation

public enum RendererMode: String, CaseIterable, Equatable {
    case automatic
    case allMono

    public init(rendererID: String) {
        self = rendererID == "equal_mono_31" ? .allMono : .automatic
    }

    public var pluginValue: String {
        switch self {
        case .automatic:
            return "auto"
        case .allMono:
            return "equal_mono_31"
        }
    }

    public var displayName: String {
        switch self {
        case .automatic:
            return "Automatic"
        case .allMono:
            return "All Mono"
        }
    }
}
