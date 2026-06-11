import SwiftUI
import VLC2SSGUICore

struct OrbisonicPalette {
    let backgroundTop: Color
    let backgroundBottom: Color
    let panel: Color
    let panelAlt: Color
    let toolbar: Color
    let stroke: Color
    let text: Color
    let secondaryText: Color
    let accent: Color
    let accentSecondary: Color
    let live: Color
    let warning: Color
    let danger: Color
    let unavailable: Color
    let vuRamp: [Color]

    var background: Color { backgroundTop }
    var info: Color { accentSecondary }

    var backgroundGradient: LinearGradient {
        LinearGradient(
            colors: [backgroundTop, backgroundBottom],
            startPoint: .top,
            endPoint: .bottom
        )
    }
}

extension OrbisonicColorScheme {
    var palette: OrbisonicPalette {
        switch self {
        case .lab:
            return OrbisonicPalette.family(
                backgroundTop: Self.rgb(7, 16, 20),
                backgroundBottom: Self.rgb(2, 7, 10),
                panel: Self.rgb(13, 24, 29).opacity(0.9),
                panelAlt: Color.white.opacity(0.045),
                toolbar: Self.rgb(5, 12, 15).opacity(0.7),
                stroke: Self.rgb(217, 251, 255).opacity(0.14),
                text: Self.rgb(239, 252, 255),
                secondaryText: Self.rgb(159, 185, 189),
                accent: Self.rgb(94, 234, 212),
                accentSecondary: Self.rgb(170, 136, 255),
                live: Self.rgb(24, 206, 15),
                warning: Self.rgb(250, 204, 21),
                danger: Self.rgb(251, 113, 133)
            )
        case .kimiPurple:
            return OrbisonicPalette.family(
                backgroundTop: Self.rgb(10, 8, 17),
                backgroundBottom: Self.rgb(0, 0, 0),
                panel: Self.rgb(20, 24, 28).opacity(0.92),
                panelAlt: Self.rgb(170, 136, 255).opacity(0.09),
                toolbar: Self.rgb(29, 33, 37).opacity(0.82),
                stroke: Color.white.opacity(0.12),
                text: Self.rgb(242, 242, 242),
                secondaryText: Self.rgb(170, 172, 173),
                accent: Self.rgb(170, 136, 255),
                accentSecondary: Self.rgb(50, 214, 191),
                live: Self.rgb(24, 206, 15),
                warning: Self.rgb(255, 178, 54),
                danger: Self.rgb(255, 54, 54)
            )
        case .daftPunkBow:
            return OrbisonicPalette.family(
                backgroundTop: Self.rgb(10, 8, 17),
                backgroundBottom: Self.rgb(0, 0, 0),
                panel: Self.rgb(20, 24, 28).opacity(0.92),
                panelAlt: Self.rgb(170, 136, 255).opacity(0.09),
                toolbar: Self.rgb(29, 33, 37).opacity(0.82),
                stroke: Color.white.opacity(0.12),
                text: Self.rgb(242, 242, 242),
                secondaryText: Self.rgb(170, 172, 173),
                accent: Self.rgb(170, 136, 255),
                accentSecondary: Self.rgb(50, 214, 191),
                live: Self.rgb(24, 206, 15),
                warning: Self.rgb(255, 178, 54),
                danger: Self.rgb(255, 54, 54),
                vuRamp: Self.daftRamp
            )
        case .rackMint:
            return Self.rackPalette(accent: Self.rackMintColor, accentSecondary: Self.rackPinkColor, warning: Self.rackBlueColor)
        case .rackPink:
            return Self.rackPalette(accent: Self.rackPinkColor, accentSecondary: Self.rackMintColor, warning: Self.rackBlueColor)
        case .rackBlue:
            return Self.rackPalette(accent: Self.rackBlueColor, accentSecondary: Self.rackMintColor, warning: Self.rackPinkColor, danger: Self.rgb(255, 109, 122))
        case .ember:
            return OrbisonicPalette.family(
                backgroundTop: Self.rgb(20, 13, 8),
                backgroundBottom: Self.rgb(6, 5, 4),
                panel: Self.rgb(27, 22, 18).opacity(0.92),
                panelAlt: Self.rgb(255, 178, 54).opacity(0.075),
                toolbar: Self.rgb(18, 13, 10).opacity(0.78),
                stroke: Self.rgb(255, 226, 177).opacity(0.16),
                text: Self.rgb(255, 246, 232),
                secondaryText: Self.rgb(203, 180, 151),
                accent: Self.rgb(255, 178, 54),
                accentSecondary: Self.rgb(94, 234, 212),
                live: Self.rgb(77, 212, 132),
                warning: Self.rgb(250, 204, 21),
                danger: Self.rgb(251, 113, 133)
            )
        case .graphite:
            return OrbisonicPalette.family(
                backgroundTop: Self.rgb(15, 16, 18),
                backgroundBottom: Self.rgb(4, 5, 6),
                panel: Self.rgb(25, 27, 30).opacity(0.94),
                panelAlt: Color.white.opacity(0.055),
                toolbar: Self.rgb(16, 18, 21).opacity(0.8),
                stroke: Color.white.opacity(0.16),
                text: Self.rgb(245, 247, 250),
                secondaryText: Self.rgb(170, 176, 184),
                accent: Self.rgb(229, 231, 235),
                accentSecondary: Self.rgb(94, 234, 212),
                live: Self.rgb(52, 211, 153),
                warning: Self.rgb(251, 191, 36),
                danger: Self.rgb(248, 113, 113)
            )
        case .flamingoGreen:
            return Self.flamingoPalette(
                panelSoft: Self.flamingoPrimaryGreen.opacity(0.08),
                stroke: Self.flamingoPrimaryGreen.opacity(0.2),
                text: Self.rgb(248, 251, 249),
                secondaryText: Self.rgb(184, 198, 195),
                accent: Self.flamingoPrimaryGreen,
                accentSecondary: Self.flamingoPinkColor,
                warning: Self.flamingoDeepGreen,
                danger: Self.flamingoDustyRose
            )
        case .flamingoPink:
            return Self.flamingoPalette(
                panelSoft: Self.flamingoDustyRose.opacity(0.1),
                stroke: Self.flamingoPinkColor.opacity(0.22),
                text: Self.rgb(255, 247, 250),
                secondaryText: Self.rgb(206, 184, 194),
                accent: Self.flamingoPinkColor,
                accentSecondary: Self.flamingoPrimaryGreen,
                warning: Self.flamingoDustyRose,
                danger: Self.flamingoPinkColor
            )
        case .dustyRose:
            return Self.flamingoPalette(
                panelSoft: Self.flamingoDustyRose.opacity(0.09),
                stroke: Self.flamingoDustyRose.opacity(0.26),
                text: Self.rgb(255, 248, 250),
                secondaryText: Self.rgb(201, 181, 189),
                accent: Self.flamingoDustyRose,
                accentSecondary: Self.flamingoPrimaryGreen,
                warning: Self.flamingoDeepGreen,
                danger: Self.flamingoPinkColor
            )
        }
    }

    private static func rackPalette(
        accent: Color,
        accentSecondary: Color,
        warning: Color,
        danger: Color? = nil
    ) -> OrbisonicPalette {
        OrbisonicPalette.family(
            backgroundTop: Self.rackPageBackground,
            backgroundBottom: Self.rackWell,
            panel: Self.rackSurface.opacity(0.94),
            panelAlt: Self.rackCard.opacity(0.92),
            toolbar: Self.rackDivider.opacity(0.88),
            stroke: Self.rackTextSecondary.opacity(0.18),
            text: Self.rackText,
            secondaryText: Self.rackTextSecondary,
            accent: accent,
            accentSecondary: accentSecondary,
            live: Self.rackMintColor,
            warning: warning,
            danger: danger ?? Self.rackPinkColor
        )
    }

    private static func flamingoPalette(
        panelSoft: Color,
        stroke: Color,
        text: Color,
        secondaryText: Color,
        accent: Color,
        accentSecondary: Color,
        warning: Color,
        danger: Color
    ) -> OrbisonicPalette {
        OrbisonicPalette.family(
            backgroundTop: Self.flamingoSecondaryDark,
            backgroundBottom: Self.flamingoPrimaryDark,
            panel: Self.flamingoPrimaryDark.opacity(0.94),
            panelAlt: panelSoft,
            toolbar: Self.flamingoSecondaryDark.opacity(0.82),
            stroke: stroke,
            text: text,
            secondaryText: secondaryText,
            accent: accent,
            accentSecondary: accentSecondary,
            live: Self.flamingoPrimaryGreen,
            warning: warning,
            danger: danger
        )
    }

    private static func rgb(_ red: Double, _ green: Double, _ blue: Double, opacity: Double = 1) -> Color {
        Color(.sRGB, red: red / 255, green: green / 255, blue: blue / 255, opacity: opacity)
    }

    private static let daftRamp = [
        rgb(167, 139, 250),
        rgb(91, 140, 255),
        rgb(34, 211, 238),
        rgb(52, 211, 153),
        rgb(253, 224, 71),
        rgb(251, 146, 60),
        rgb(239, 68, 68)
    ]

    private static let flamingoPrimaryDark = rgb(30, 33, 42)
    private static let flamingoSecondaryDark = rgb(42, 46, 56)
    private static let flamingoPrimaryGreen = rgb(46, 204, 138)
    private static let flamingoDeepGreen = rgb(25, 123, 103)
    private static let flamingoPinkColor = rgb(244, 143, 170)
    private static let flamingoDustyRose = rgb(167, 84, 114)

    private static let rackPageBackground = rgb(38, 41, 44)
    private static let rackSurface = rgb(76, 79, 82)
    private static let rackDivider = rgb(62, 65, 68)
    private static let rackCard = rgb(47, 50, 53)
    private static let rackWell = rgb(32, 34, 38)
    private static let rackText = rgb(252, 255, 255)
    private static let rackTextSecondary = rgb(208, 212, 216)
    private static let rackMintColor = rgb(121, 228, 184)
    private static let rackPinkColor = rgb(238, 164, 230)
    private static let rackBlueColor = rgb(118, 203, 248)
}

extension OrbisonicPalette {
    static func family(
        backgroundTop: Color,
        backgroundBottom: Color,
        panel: Color,
        panelAlt: Color,
        toolbar: Color,
        stroke: Color,
        text: Color,
        secondaryText: Color,
        accent: Color,
        accentSecondary: Color,
        live: Color,
        warning: Color,
        danger: Color,
        vuRamp: [Color]? = nil
    ) -> OrbisonicPalette {
        OrbisonicPalette(
            backgroundTop: backgroundTop,
            backgroundBottom: backgroundBottom,
            panel: panel,
            panelAlt: panelAlt,
            toolbar: toolbar,
            stroke: stroke,
            text: text,
            secondaryText: secondaryText,
            accent: accent,
            accentSecondary: accentSecondary,
            live: live,
            warning: warning,
            danger: danger,
            unavailable: secondaryText.opacity(0.55),
            vuRamp: vuRamp ?? [accent, accentSecondary, live, warning, danger]
        )
    }
}

private struct OrbisonicPaletteKey: EnvironmentKey {
    static let defaultValue = OrbisonicColorScheme.defaultScheme.palette
}

extension EnvironmentValues {
    var orbisonicPalette: OrbisonicPalette {
        get { self[OrbisonicPaletteKey.self] }
        set { self[OrbisonicPaletteKey.self] = newValue }
    }
}

extension View {
    func orbisonicPalette(_ palette: OrbisonicPalette) -> some View {
        environment(\.orbisonicPalette, palette)
    }
}

enum VLC2SSDesign {
    static var activeSchemeID = OrbisonicColorScheme.defaultScheme.rawValue

    private static var palette: OrbisonicPalette {
        OrbisonicColorScheme.from(rawValue: activeSchemeID).palette
    }

    static var background: Color { palette.background }
    static var panel: Color { palette.panel }
    static var panelAlt: Color { palette.panelAlt }
    static var stroke: Color { palette.stroke }
    static var text: Color { palette.text }
    static var secondaryText: Color { palette.secondaryText }
    static var purple: Color { palette.accent }
    static var live: Color { palette.live }
    static var info: Color { palette.info }
    static var warning: Color { palette.warning }
    static var danger: Color { palette.danger }
    static var unavailable: Color { palette.unavailable }
    static let panelRadius: CGFloat = 8
    static let controlRadius: CGFloat = 6
}

enum VLC2SSDisplayText {
    static let placeholder = "-"

    static func value(_ rawValue: String) -> String {
        let trimmed = rawValue.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmed.isEmpty || placeholderValues.contains(trimmed.lowercased()) ? placeholder : trimmed
    }

    static func outputDevice(_ rawValue: String) -> String {
        value(rawValue)
    }

    private static let placeholderValues: Set<String> = [
        "not set",
        "unavailable",
        "unavailable device",
        "not live",
        "not moving"
    ]
}

struct OrbisonicButtonStyle: ButtonStyle {
    @Environment(\.isEnabled) private var isEnabled
    @Environment(\.orbisonicPalette) private var palette

    var isActive = false
    var accent: Color?

    func makeBody(configuration: Configuration) -> some View {
        let activeAccent = accent ?? palette.accent
        configuration.label
            .font(.system(size: 12, weight: .bold))
            .foregroundStyle(isEnabled ? (isActive ? palette.text : palette.secondaryText) : palette.secondaryText.opacity(0.58))
            .frame(minHeight: 34)
            .padding(.horizontal, 12)
            .background(
                RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous)
                    .fill(buttonFill(configuration: configuration, activeAccent: activeAccent))
            )
            .overlay(
                RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous)
                    .stroke(isEnabled ? (isActive ? activeAccent.opacity(0.55) : palette.stroke) : palette.stroke.opacity(0.48), lineWidth: 1)
            )
            .opacity(isEnabled ? 1 : 0.62)
    }

    private func buttonFill(configuration: Configuration, activeAccent: Color) -> Color {
        if !isEnabled {
            return Color.white.opacity(0.024)
        }
        if isActive {
            return activeAccent.opacity(configuration.isPressed ? 0.22 : 0.14)
        }
        return Color.white.opacity(configuration.isPressed ? 0.075 : 0.045)
    }
}

extension ProviderState {
    var uiColor: Color {
        switch self {
        case .active:
            return VLC2SSDesign.live
        case .stale:
            return VLC2SSDesign.warning
        case .invalid:
            return VLC2SSDesign.danger
        case .noProvider:
            return VLC2SSDesign.unavailable
        }
    }
}

struct WorkbenchPanel<Content: View>: View {
    @Environment(\.orbisonicPalette) private var palette

    let title: String
    var titleAccessory: String?
    @ViewBuilder var content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack {
                Text(title)
                    .font(.system(size: 13, weight: .semibold))
                    .foregroundStyle(palette.text)
                Spacer(minLength: 8)
                if let titleAccessory {
                    Text(titleAccessory)
                        .font(.system(size: 11, weight: .medium))
                        .foregroundStyle(palette.secondaryText)
                        .lineLimit(1)
                }
            }
            content
        }
        .padding(12)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(palette.panel)
        .overlay(
            RoundedRectangle(cornerRadius: 8)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: 8))
    }
}

enum DisclosureTrayStyle {
    case stage
    case diagnostics
    case inline

    func fill(in palette: OrbisonicPalette) -> Color {
        switch self {
        case .stage:
            return palette.panel
        case .diagnostics:
            return palette.panelAlt.opacity(0.78)
        case .inline:
            return Color.black.opacity(0.14)
        }
    }

    var padding: CGFloat {
        switch self {
        case .stage:
            return 14
        case .diagnostics:
            return 14
        case .inline:
            return 8
        }
    }

    var cornerRadius: CGFloat {
        switch self {
        case .stage, .diagnostics:
            return VLC2SSDesign.panelRadius
        case .inline:
            return VLC2SSDesign.controlRadius
        }
    }
}

struct DisclosureTray<Content: View>: View {
    @Environment(\.orbisonicPalette) private var palette

    @Binding var isExpanded: Bool
    let title: String
    var titleFontSize: CGFloat = 13
    var headerMinHeight: CGFloat = 34
    var contentTopPadding: CGFloat = 10
    var contentSpacing: CGFloat = 12
    var style: DisclosureTrayStyle = .stage
    @ViewBuilder var content: () -> Content

    var body: some View {
        Group {
            if isExpanded {
                VStack(alignment: .leading, spacing: 0) {
                    Button {
                        toggle()
                    } label: {
                        header
                            .frame(maxWidth: .infinity, minHeight: headerMinHeight, alignment: .leading)
                            .contentShape(Rectangle())
                    }
                    .buttonStyle(.plain)
                    .accessibilityLabel(title)
                    .accessibilityValue("Expanded")
                    .accessibilityIdentifier(automationIdentifier)

                    VStack(alignment: .leading, spacing: contentSpacing) {
                        content()
                    }
                    .padding(.top, contentTopPadding)
                }
                .padding(style.padding)
            } else {
                Button {
                    toggle()
                } label: {
                    header
                        .frame(maxWidth: .infinity, minHeight: headerMinHeight, alignment: .leading)
                        .padding(style.padding)
                        .contentShape(
                            RoundedRectangle(cornerRadius: style.cornerRadius, style: .continuous)
                        )
                }
                .buttonStyle(.plain)
                .accessibilityLabel(title)
                .accessibilityValue("Collapsed")
                .accessibilityIdentifier(automationIdentifier)
            }
        }
        .background(
            RoundedRectangle(cornerRadius: style.cornerRadius, style: .continuous)
                .fill(style.fill(in: palette))
                .overlay(
                    RoundedRectangle(cornerRadius: style.cornerRadius, style: .continuous)
                        .stroke(palette.stroke, lineWidth: 1)
                )
        )
        .clipShape(RoundedRectangle(cornerRadius: style.cornerRadius, style: .continuous))
    }

    private var header: some View {
        HStack(spacing: 9) {
            Image(systemName: isExpanded ? "chevron.down" : "chevron.right")
                .font(.system(size: 11, weight: .bold))
                .foregroundStyle(palette.info)
                .frame(width: 14)
            Text(title)
                .font(.system(size: titleFontSize, weight: .bold))
                .foregroundStyle(palette.text)
                .lineLimit(1)
            Spacer(minLength: 0)
        }
    }

    private func toggle() {
        withAnimation(.easeInOut(duration: 0.14)) {
            isExpanded.toggle()
        }
    }

    private var automationIdentifier: String {
        let slug = title
            .lowercased()
            .components(separatedBy: CharacterSet.alphanumerics.inverted)
            .filter { !$0.isEmpty }
            .joined(separator: "-")
        return "vlc2ss.tray.\(slug)"
    }
}

struct MeterPill: View {
    @Environment(\.orbisonicPalette) private var palette

    let label: String
    let value: String
    var accent: Color?

    var body: some View {
        let activeAccent = accent ?? palette.info

        HStack(spacing: 5) {
            Text(label)
                .font(.system(size: 10, weight: .bold))
                .foregroundStyle(palette.secondaryText)
            Text(value)
                .font(.system(size: 12, weight: .bold, design: .monospaced))
                .foregroundStyle(activeAccent)
        }
        .padding(.horizontal, 8)
        .frame(height: 26)
        .background(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous)
                .fill(Color.black.opacity(0.16))
                .overlay(
                    RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous)
                        .stroke(palette.stroke, lineWidth: 1)
                )
        )
    }
}

struct VUMeterPanel: View {
    @Environment(\.orbisonicPalette) private var palette
    @State private var ballistics = VUMeterBallisticsBank()

    let title: String
    let levels: [TelemetryLevel]
    let expectedCount: Int
    let style: VUMeterVisualStyle
    var settings: VUMeterDisplaySettings = .defaultSettings
    var signalRole: VUMeterSignalRole = .input
    var isTelemetryBacked = false
    var minHeight: CGFloat = 180
    var labelProvider: (Int) -> String = { "\($0 + 1)" }

    private var displayLevels: [TelemetryLevel] {
        let count = min(max(expectedCount, 0), 32)
        let displaySettings = settings.clamped()
        return (0..<count).map { index in
            let level = index < levels.count ? levels[index] : TelemetryLevel()
            return displaySettings.displayLevel(for: level, role: signalRole)
        }
    }

    private var shouldAnimate: Bool {
        isTelemetryBacked && (
            displayLevels.contains { $0.displayActivity > 0.0001 } ||
            ballistics.hasDisplayActivity()
        )
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack(alignment: .firstTextBaseline, spacing: 12) {
                Text(title)
                    .font(.system(size: 15, weight: .bold))
                    .foregroundStyle(palette.text)
                Spacer(minLength: 0)
            }

            meterCanvas
            .frame(maxWidth: .infinity, minHeight: minHeight, maxHeight: minHeight)
            .background(
                RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous)
                    .fill(Color.black.opacity(0.28))
                    .overlay(
                        RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous)
                            .stroke(palette.stroke, lineWidth: 1)
                    )
            )
            .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous))
        }
        .padding(16)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(
            RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous)
                .fill(palette.panelAlt.opacity(0.82))
                .overlay(
                    RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous)
                        .stroke(palette.stroke, lineWidth: 1)
                )
        )
    }

    @ViewBuilder
    private var meterCanvas: some View {
        if shouldAnimate {
            TimelineView(.animation(minimumInterval: 1.0 / 30.0)) { timeline in
                meterCanvas(time: timeline.date.timeIntervalSinceReferenceDate)
            }
        } else {
            meterCanvas(time: 0)
        }
    }

    private func meterCanvas(time: TimeInterval) -> some View {
        let preparedLevels = preparedDisplayLevels(time: time)
        return Canvas { context, size in
            VUMeterRenderer.draw(
                levels: preparedLevels,
                labels: preparedLevels.indices.map(labelProvider),
                style: style,
                settings: settings.clamped(),
                time: time,
                context: &context,
                size: size
            )
        }
    }

    private func preparedDisplayLevels(time: TimeInterval) -> [VUMeterDisplayLevel] {
        guard isTelemetryBacked else {
            ballistics.reset()
            return immediateDisplayLevels()
        }
        return ballistics.displayLevels(
            rawLevels: levels,
            expectedCount: expectedCount,
            settings: settings,
            role: signalRole,
            timestamp: time
        )
    }

    private func immediateDisplayLevels() -> [VUMeterDisplayLevel] {
        let count = min(max(expectedCount, 0), 32)
        let displaySettings = settings.clamped()
        return (0..<count).map { index in
            let level = index < levels.count ? levels[index] : TelemetryLevel()
            return VUMeterDisplayLevel.immediate(
                source: level,
                targetLinear: displaySettings.displayActivity(for: level, role: signalRole),
                configuration: displaySettings.ballisticsConfiguration
            )
        }
    }
}

struct VUMeterStylePreview: View {
    @Environment(\.orbisonicPalette) private var palette

    let style: VUMeterVisualStyle
    var settings: VUMeterDisplaySettings = .defaultSettings

    private let previewLevels: [TelemetryLevel] = [
        TelemetryLevel(samplePeakLinear: 0.28, rmsLinear: 0.16, sampleCount: 1),
        TelemetryLevel(samplePeakLinear: 0.76, rmsLinear: 0.48, sampleCount: 1),
        TelemetryLevel(samplePeakLinear: 0.48, rmsLinear: 0.28, sampleCount: 1),
        TelemetryLevel(samplePeakLinear: 0.12, rmsLinear: 0.06, sampleCount: 1),
        TelemetryLevel(samplePeakLinear: 0.92, rmsLinear: 0.64, sampleCount: 1),
        TelemetryLevel(samplePeakLinear: 0.36, rmsLinear: 0.20, sampleCount: 1)
    ]

    private var displayPreviewLevels: [VUMeterDisplayLevel] {
        let displaySettings = settings.clamped()
        return previewLevels.map { level in
            let target = displaySettings.displayActivity(for: level, role: .sonicSphere)
            return VUMeterDisplayLevel.immediate(
                source: level,
                targetLinear: target,
                configuration: displaySettings.ballisticsConfiguration
            )
        }
    }

    var body: some View {
        Canvas { context, size in
            VUMeterRenderer.draw(
                levels: displayPreviewLevels,
                labels: displayPreviewLevels.indices.map { "\($0 + 1)" },
                style: style,
                settings: settings.clamped(),
                time: 0,
                context: &context,
                size: size,
                showLabels: false
            )
        }
        .background(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous)
                .fill(Color.black.opacity(0.22))
                .overlay(
                    RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous)
                        .stroke(palette.stroke.opacity(0.7), lineWidth: 1)
                )
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius, style: .continuous))
    }
}

private enum VUMeterRenderer {
    static func draw(
        levels: [VUMeterDisplayLevel],
        labels: [String],
        style: VUMeterVisualStyle,
        settings: VUMeterDisplaySettings = .defaultSettings,
        time: TimeInterval,
        context: inout GraphicsContext,
        size: CGSize,
        showLabels: Bool = true
    ) {
        let bounds = CGRect(origin: .zero, size: size)
        drawBackground(in: bounds, context: &context)

        guard !levels.isEmpty else {
            context.draw(
                Text("NO CHANNELS")
                    .font(.system(size: 12, weight: .bold))
                    .foregroundColor(VLC2SSDesign.secondaryText),
                at: CGPoint(x: size.width / 2, y: size.height / 2)
            )
            return
        }

        let settings = settings.clamped()
        switch style {
        case .mirror:
            drawMirrorBars(levels: levels, labels: labels, settings: settings, time: time, context: &context, bounds: bounds, showLabels: showLabels)
        case .classicSpectrum, .ledBars, .prismGlow:
            drawSpectrumBars(levels: levels, labels: labels, style: style, settings: settings, time: time, context: &context, bounds: bounds, showLabels: showLabels)
        }
    }

    private static func drawSpectrumBars(
        levels: [VUMeterDisplayLevel],
        labels: [String],
        style: VUMeterVisualStyle,
        settings: VUMeterDisplaySettings,
        time: TimeInterval,
        context: inout GraphicsContext,
        bounds: CGRect,
        showLabels: Bool
    ) {
        let content = bounds.insetBy(dx: max(16, bounds.width * 0.026), dy: max(16, bounds.height * 0.052))
        let labelHeight: CGFloat = levels.count <= 16 ? 24 : 18
        let reflectionHeight = style == .ledBars ? CGFloat(0) : content.height * 0.17
        let labelGap: CGFloat = (style == .ledBars ? 8 : 11) * CGFloat(settings.resolvedLabelGapScale)
        let meterRect = CGRect(
            x: content.minX,
            y: content.minY,
            width: content.width,
            height: max(1, content.height - labelHeight - labelGap - reflectionHeight)
        )
        let bars = verticalBarFrames(count: levels.count, rect: meterRect, settings: settings)
        let outlineWeight = CGFloat(settings.resolvedOutlineWeight)

        for index in 0..<min(levels.count, bars.count) {
            let displayLevel = levels[index]
            let level = CGFloat(displayLevel.activity)
            let peakHoldLevel = CGFloat(displayLevel.peakHoldActivity)
            let barRect = bars[index]
            let shell = Path(roundedRect: barRect, cornerRadius: min(4, barRect.width * 0.22))
            context.fill(shell, with: .color(Color.white.opacity(0.035)))
            context.stroke(shell, with: .color(outlineColor(level).opacity(0.42 + Double(level) * 0.34)), lineWidth: outlineWeight)

            if style == .ledBars {
                drawLedBar(level: level, index: index, rect: barRect, time: time, context: &context)
            } else {
                drawFilledBar(level: level, index: index, rect: barRect, style: style, time: time, context: &context)
                drawReflection(level: level, index: index, rect: barRect, time: time, context: &context)
            }
            drawPeakCap(
                level: peakHoldLevel,
                isHeld: displayLevel.isPeakHeld,
                index: index,
                rect: barRect,
                time: time,
                context: &context
            )

            if showLabels, shouldShowLabel(index: index, count: levels.count), index < labels.count {
                context.draw(
                    Text(labels[index])
                        .font(.system(size: 10, weight: .bold, design: .monospaced))
                        .foregroundColor(VLC2SSDesign.secondaryText),
                    at: CGPoint(x: barRect.midX, y: content.maxY - 2),
                    anchor: .bottom
                )
            }
        }
    }

    private static func drawMirrorBars(
        levels: [VUMeterDisplayLevel],
        labels: [String],
        settings: VUMeterDisplaySettings,
        time: TimeInterval,
        context: inout GraphicsContext,
        bounds: CGRect,
        showLabels: Bool
    ) {
        let content = bounds.insetBy(dx: max(16, bounds.width * 0.026), dy: max(18, bounds.height * 0.06))
        let labelHeight: CGFloat = levels.count <= 16 ? 24 : 18
        let meterRect = CGRect(
            x: content.minX,
            y: content.minY,
            width: content.width,
            height: max(1, content.height - labelHeight)
        )
        let centerY = meterRect.midY
        var centerLine = Path()
        centerLine.move(to: CGPoint(x: meterRect.minX, y: centerY))
        centerLine.addLine(to: CGPoint(x: meterRect.maxX, y: centerY))
        context.stroke(centerLine, with: .color(VLC2SSDesign.info.opacity(0.2)), lineWidth: max(0.5, CGFloat(settings.resolvedOutlineWeight) * 0.8))

        let bars = verticalBarFrames(count: levels.count, rect: meterRect, settings: settings)
        let outlineWeight = CGFloat(settings.resolvedOutlineWeight)
        for index in 0..<min(levels.count, bars.count) {
            let displayLevel = levels[index]
            let level = CGFloat(displayLevel.activity)
            let peakHoldLevel = CGFloat(displayLevel.peakHoldActivity)
            let barRect = bars[index]
            let halfHeight = meterRect.height * 0.46 * level
            let color = barColor(level: level, index: index, time: time)
            let shell = Path(roundedRect: barRect, cornerRadius: min(4, barRect.width * 0.22))
            context.fill(shell, with: .color(Color.white.opacity(0.026)))
            context.stroke(shell, with: .color(outlineColor(level).opacity(0.36 + Double(level) * 0.3)), lineWidth: outlineWeight)

            if level > 0 {
                let upper = CGRect(x: barRect.minX, y: centerY - halfHeight, width: barRect.width, height: halfHeight)
                let lower = CGRect(x: barRect.minX, y: centerY, width: barRect.width, height: halfHeight)
                var glow = context
                glow.addFilter(.shadow(color: color.opacity(0.34), radius: 10, x: 0, y: 0))
                glow.fill(Path(roundedRect: upper, cornerRadius: min(4, barRect.width * 0.22)), with: .color(color.opacity(0.84)))
                glow.fill(Path(roundedRect: lower, cornerRadius: min(4, barRect.width * 0.22)), with: .color(color.opacity(0.48)))
            }
            drawPeakCap(
                level: peakHoldLevel,
                isHeld: displayLevel.isPeakHeld,
                index: index,
                rect: CGRect(x: barRect.minX, y: meterRect.minY, width: barRect.width, height: meterRect.height / 2),
                time: time,
                context: &context
            )

            if showLabels, shouldShowLabel(index: index, count: levels.count), index < labels.count {
                context.draw(
                    Text(labels[index])
                        .font(.system(size: 10, weight: .bold, design: .monospaced))
                        .foregroundColor(VLC2SSDesign.secondaryText),
                    at: CGPoint(x: barRect.midX, y: content.maxY - 2),
                    anchor: .bottom
                )
            }
        }
    }

    private static func drawBackground(in bounds: CGRect, context: inout GraphicsContext) {
        context.fill(
            Path(bounds),
            with: .linearGradient(
                Gradient(colors: [
                    Color(red: 1 / 255, green: 6 / 255, blue: 8 / 255),
                    Color(red: 9 / 255, green: 19 / 255, blue: 25 / 255),
                    Color.black.opacity(0.92)
                ]),
                startPoint: CGPoint(x: bounds.midX, y: bounds.minY),
                endPoint: CGPoint(x: bounds.midX, y: bounds.maxY)
            )
        )

        for line in 1..<8 {
            let y = bounds.minY + bounds.height * CGFloat(line) / 8
            var path = Path()
            path.move(to: CGPoint(x: bounds.minX, y: y))
            path.addLine(to: CGPoint(x: bounds.maxX, y: y))
            context.stroke(path, with: .color(VLC2SSDesign.stroke.opacity(0.32)), lineWidth: 1)
        }
    }

    private static func verticalBarFrames(count: Int, rect: CGRect, settings: VUMeterDisplaySettings) -> [CGRect] {
        let count = max(count, 1)
        let baseWidth = VUMeterDisplayMetrics.barWidth(
            containerWidth: Double(rect.width),
            channelCount: count
        )
        let widthScale = settings.resolvedElementScale / VUMeterDisplaySettings.elementScaleCenter
        let maxWidthScale = settings.resolvedMaxSizeRatio / VUMeterDisplaySettings.maxSizeRatioCenter
        let gapRatio = VUMeterDisplayMetrics.gapRatio * settings.resolvedLabelGapScale
        let fitWidth = Double(rect.width) / (Double(count) + gapRatio * Double(max(count - 1, 0)))
        let rawWidth = baseWidth * widthScale
        let width = CGFloat(max(
            VUMeterDisplayMetrics.minBarWidth,
            min(VUMeterDisplayMetrics.maxBarWidth * maxWidthScale, min(rawWidth, fitWidth))
        ))
        let gap = width * CGFloat(gapRatio)
        let totalWidth = CGFloat(count) * width + CGFloat(max(count - 1, 0)) * gap
        let startX = rect.midX - totalWidth / 2
        return (0..<count).map { index in
            CGRect(
                x: startX + CGFloat(index) * (width + gap),
                y: rect.minY,
                width: width,
                height: rect.height
            )
        }
    }

    private static func outlineColor(_ level: CGFloat) -> Color {
        if level > 0.94 {
            return VLC2SSDesign.danger
        }
        if level > 0.72 {
            return VLC2SSDesign.warning
        }
        return VLC2SSDesign.text
    }

    private static func drawFilledBar(
        level: CGFloat,
        index: Int,
        rect: CGRect,
        style: VUMeterVisualStyle,
        time: TimeInterval,
        context: inout GraphicsContext
    ) {
        guard level > 0 else {
            return
        }
        let fillHeight = max(rect.width * 0.8, rect.height * level)
        let fillRect = CGRect(
            x: rect.minX,
            y: rect.maxY - min(rect.height, fillHeight),
            width: rect.width,
            height: min(rect.height, fillHeight)
        )
        let path = Path(roundedRect: fillRect, cornerRadius: min(4, rect.width * 0.24))
        var glow = context
        glow.addFilter(.shadow(color: barColor(level: level, index: index, time: time).opacity(style == .prismGlow ? 0.42 : 0.22), radius: style == .prismGlow ? 14 : 7, x: 0, y: 0))
        glow.fill(
            path,
            with: .linearGradient(
                Gradient(stops: daftPunkStops(opacity: 0.26 + Double(level) * 0.64)),
                startPoint: CGPoint(x: fillRect.midX, y: fillRect.maxY),
                endPoint: CGPoint(x: fillRect.midX, y: fillRect.minY)
            )
        )
    }

    private static func drawLedBar(
        level: CGFloat,
        index: Int,
        rect: CGRect,
        time: TimeInterval,
        context: inout GraphicsContext
    ) {
        let segments = max(9, min(30, Int(rect.height / 9)))
        let gap: CGFloat = 2
        let segmentHeight = max(2, (rect.height - gap * CGFloat(segments - 1)) / CGFloat(segments))
        let litSegments = Int((level * CGFloat(segments)).rounded(.up))
        for segment in 0..<segments {
            let y = rect.maxY - CGFloat(segment + 1) * segmentHeight - CGFloat(segment) * gap
            let segmentRect = CGRect(x: rect.minX, y: y, width: rect.width, height: segmentHeight)
            let lit = segment < litSegments
            let segmentLevel = CGFloat(segment + 1) / CGFloat(segments)
            let color = lit
                ? barColor(level: max(level, segmentLevel), index: index, time: time)
                : Color.white.opacity(0.055)
            context.fill(
                Path(roundedRect: segmentRect, cornerRadius: min(2, segmentHeight * 0.35)),
                with: .color(color.opacity(lit ? 0.9 : 1))
            )
        }
    }

    private static func drawReflection(
        level: CGFloat,
        index: Int,
        rect: CGRect,
        time: TimeInterval,
        context: inout GraphicsContext
    ) {
        guard level > 0 else {
            return
        }
        let height = min(rect.height * 0.28, rect.height * level * 0.34)
        let reflection = CGRect(x: rect.minX, y: rect.maxY + 6, width: rect.width, height: height)
        let color = barColor(level: level, index: index, time: time)
        context.fill(
            Path(roundedRect: reflection, cornerRadius: min(4, rect.width * 0.2)),
            with: .linearGradient(
                Gradient(colors: [color.opacity(0.22), color.opacity(0.0)]),
                startPoint: CGPoint(x: reflection.midX, y: reflection.minY),
                endPoint: CGPoint(x: reflection.midX, y: reflection.maxY)
            )
        )
    }

    private static func drawPeakCap(
        level: CGFloat,
        isHeld: Bool,
        index: Int,
        rect: CGRect,
        time: TimeInterval,
        context: inout GraphicsContext
    ) {
        guard level > 0.01 else {
            return
        }
        let capHeight: CGFloat = isHeld ? 4 : 3
        let capY = rect.maxY - rect.height * level
        let capRect = CGRect(
            x: rect.minX - min(2, rect.width * 0.1),
            y: max(rect.minY, capY - capHeight / 2),
            width: rect.width + min(4, rect.width * 0.2),
            height: capHeight
        )
        let color = isHeld
            ? (level > 0.92 ? VLC2SSDesign.danger : VLC2SSDesign.text)
            : (level > 0.92 ? VLC2SSDesign.danger : barColor(level: level, index: index, time: time))
        context.fill(
            Path(roundedRect: capRect, cornerRadius: 1.5),
            with: .color(color.opacity(isHeld ? 0.98 : 0.9))
        )
    }

    private static func barColor(level: CGFloat, index: Int, time: TimeInterval) -> Color {
        if level > 0.94 {
            return VLC2SSDesign.danger
        }
        let hue = (Double(index) * 0.085 + time * 0.025).truncatingRemainder(dividingBy: 1)
        if level > 0.78 {
            return VLC2SSDesign.warning
        }
        return Color(hue: hue, saturation: 0.72, brightness: 0.96)
    }

    private static func daftPunkStops(opacity: Double) -> [Gradient.Stop] {
        [
            Gradient.Stop(color: Color(red: 142 / 255, green: 95 / 255, blue: 255 / 255).opacity(opacity), location: 0.00),
            Gradient.Stop(color: Color(red: 62 / 255, green: 126 / 255, blue: 255 / 255).opacity(opacity), location: 0.18),
            Gradient.Stop(color: Color(red: 43 / 255, green: 213 / 255, blue: 255 / 255).opacity(opacity), location: 0.34),
            Gradient.Stop(color: Color(red: 24 / 255, green: 206 / 255, blue: 15 / 255).opacity(opacity), location: 0.50),
            Gradient.Stop(color: Color(red: 255 / 255, green: 218 / 255, blue: 73 / 255).opacity(opacity), location: 0.66),
            Gradient.Stop(color: Color(red: 255 / 255, green: 149 / 255, blue: 54 / 255).opacity(opacity), location: 0.82),
            Gradient.Stop(color: Color(red: 255 / 255, green: 54 / 255, blue: 54 / 255).opacity(opacity), location: 1.00)
        ]
    }

    private static func shouldShowLabel(index: Int, count: Int) -> Bool {
        if count <= 32 {
            return true
        }
        let stride = Int(ceil(Double(count) / 16.0))
        return index.isMultiple(of: max(stride, 1))
    }
}

struct MetricCell: View {
    let label: String
    let value: String
    var color: Color = VLC2SSDesign.text

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(label)
                .font(.system(size: 10, weight: .medium))
                .foregroundStyle(VLC2SSDesign.secondaryText)
                .lineLimit(1)
            Text(value.isEmpty ? "unavailable" : value)
                .font(.system(size: 13, weight: .semibold, design: .monospaced))
                .foregroundStyle(color)
                .lineLimit(1)
                .minimumScaleFactor(0.75)
        }
        .frame(minWidth: 92, maxWidth: .infinity, alignment: .leading)
        .padding(.vertical, 8)
        .padding(.horizontal, 10)
        .background(VLC2SSDesign.panelAlt)
        .overlay(
            RoundedRectangle(cornerRadius: 6)
                .stroke(VLC2SSDesign.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: 6))
    }
}

struct LevelBar: View {
    let value: Double
    var tint: Color

    var body: some View {
        GeometryReader { proxy in
            ZStack(alignment: .leading) {
                Rectangle()
                    .fill(Color.black.opacity(0.34))
                Rectangle()
                    .fill(tint)
                    .frame(width: max(2, proxy.size.width * value))
                Rectangle()
                    .stroke(VLC2SSDesign.stroke, lineWidth: 1)
            }
        }
        .frame(height: 8)
        .clipShape(RoundedRectangle(cornerRadius: 3))
    }
}
