import Foundation

public enum ProviderState: String, CaseIterable, Equatable {
    case noProvider = "no_provider"
    case stale
    case active
    case invalid

    public init(rawStatus: Int32) {
        switch rawStatus {
        case 1:
            self = .stale
        case 2:
            self = .active
        case 3:
            self = .invalid
        default:
            self = .noProvider
        }
    }

    public var displayName: String {
        switch self {
        case .noProvider:
            return "No Provider"
        case .stale:
            return "Stale"
        case .active:
            return "Live"
        case .invalid:
            return "Invalid"
        }
    }

    public var isUsableProvider: Bool {
        self == .active || self == .stale || self == .invalid
    }
}
