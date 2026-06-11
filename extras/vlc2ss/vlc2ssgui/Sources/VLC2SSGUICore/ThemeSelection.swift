import Foundation

public enum OrbisonicColorScheme: String, CaseIterable, Identifiable, Sendable {
    case lab
    case kimiPurple
    case daftPunkBow
    case rackMint
    case rackPink
    case rackBlue
    case ember
    case graphite
    case flamingoGreen
    case flamingoPink
    case dustyRose

    public var id: String { rawValue }

    public static let defaultScheme: OrbisonicColorScheme = .daftPunkBow

    public var name: String {
        switch self {
        case .lab:
            return "Orbisonic Lab"
        case .kimiPurple:
            return "Kimi Purple"
        case .daftPunkBow:
            return "Daft Punk Bow"
        case .rackMint:
            return "Rack Mint"
        case .rackPink:
            return "Rack Pink"
        case .rackBlue:
            return "Rack Blue"
        case .ember:
            return "Ember Console"
        case .graphite:
            return "Graphite"
        case .flamingoGreen:
            return "Flamingo Green"
        case .flamingoPink:
            return "Flamingo Pink"
        case .dustyRose:
            return "Dusty Rose"
        }
    }

    public var subtitle: String {
        switch self {
        case .lab:
            return "Cyan technical workbench"
        case .kimiPurple:
            return "Vital-inspired purple glow"
        case .daftPunkBow:
            return "Rainbow VU speaker metering"
        case .rackMint:
            return "Dark rack with mint signal"
        case .rackPink:
            return "Dark rack with delay pink"
        case .rackBlue:
            return "Dark rack with phaser blue"
        case .ember:
            return "Warm amber monitoring room"
        case .graphite:
            return "Neutral high-contrast surface"
        case .flamingoGreen:
            return "Green lead with pink lift"
        case .flamingoPink:
            return "Pink lead with green support"
        case .dustyRose:
            return "Rose lead with deep green support"
        }
    }

    public static func normalizedRawValue(_ rawValue: String) -> String {
        from(rawValue: rawValue).rawValue
    }

    public static func from(rawValue: String) -> OrbisonicColorScheme {
        let trimmed = rawValue.trimmingCharacters(in: .whitespacesAndNewlines)
        if let scheme = OrbisonicColorScheme(rawValue: trimmed) {
            return scheme
        }
        if let scheme = allCases.first(where: { $0.name == trimmed }) {
            return scheme
        }
        let normalized = trimmed
            .lowercased()
            .replacingOccurrences(of: " ", with: "")
            .replacingOccurrences(of: "-", with: "")
            .replacingOccurrences(of: "_", with: "")
        if let scheme = allCases.first(where: {
            $0.rawValue.lowercased() == normalized ||
            $0.name.lowercased().replacingOccurrences(of: " ", with: "") == normalized
        }) {
            return scheme
        }
        return defaultScheme
    }
}

public extension VUMeterVisualStyle {
    var shapeLabel: String {
        switch self {
        case .prismGlow, .classicSpectrum, .ledBars:
            return "Vertical bars"
        case .mirror:
            return "Mirror bars"
        }
    }

    var motionLabel: String {
        switch self {
        case .prismGlow:
            return "Prism glow"
        case .classicSpectrum:
            return "Spectrum"
        case .ledBars:
            return "LED steps"
        case .mirror:
            return "Center split"
        }
    }
}
