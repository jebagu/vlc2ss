import Foundation
import SwiftUI
import VLC2SSGUICore

struct MainTabView: View {
    @Environment(\.orbisonicPalette) private var palette

    let snapshot: TelemetrySnapshot
    let vuMeterStyle: VUMeterVisualStyle
    let setVUMeterStyle: (VUMeterVisualStyle) -> Void

    @AppStorage("vlc2ss.vuMeterReferenceDbFS") private var referenceDbFS = VUMeterDisplaySettings.defaultSettings.referenceDbFS
    @AppStorage("vlc2ss.vuMeterMinimumDbFS") private var meterMinimumDbFS = VUMeterDisplaySettings.defaultSettings.meterMinimumDbFS
    @AppStorage("vlc2ss.vuMeterResponseMode") private var responseModeRawValue = VUMeterResponseMode.standard.rawValue
    @AppStorage("vlc2ss.vuMeterMonitorTrimDb") private var monitorTrimDb = VUMeterDisplaySettings.defaultSettings.monitorTrimDb
    @AppStorage("vlc2ss.vuMeterSonicSphereTrimDb") private var sonicSphereTrimDb = VUMeterDisplaySettings.defaultSettings.sonicSphereTrimDb
    @AppStorage("vlc2ss.vuMeterElementScaleOffset") private var elementScaleOffset = VUMeterDisplaySettings.defaultSettings.elementScaleOffset
    @AppStorage("vlc2ss.vuMeterMaxSizeRatioOffset") private var maxSizeRatioOffset = VUMeterDisplaySettings.defaultSettings.maxSizeRatioOffset
    @AppStorage("vlc2ss.vuMeterOutlineWeightOffset") private var outlineWeightOffset = VUMeterDisplaySettings.defaultSettings.outlineWeightOffset
    @AppStorage("vlc2ss.vuMeterLabelGapOffset") private var labelGapOffset = VUMeterDisplaySettings.defaultSettings.labelGapOffset

    @State private var vuOptionsExpanded = false

    private var responseMode: VUMeterResponseMode {
        VUMeterResponseMode(rawValue: responseModeRawValue) ?? .standard
    }

    private var displaySettings: VUMeterDisplaySettings {
        VUMeterDisplaySettings(
            referenceDbFS: referenceDbFS,
            meterMinimumDbFS: meterMinimumDbFS,
            responseMode: responseMode,
            monitorTrimDb: monitorTrimDb,
            sonicSphereTrimDb: sonicSphereTrimDb,
            elementScaleOffset: elementScaleOffset,
            maxSizeRatioOffset: maxSizeRatioOffset,
            outlineWeightOffset: outlineWeightOffset,
            labelGapOffset: labelGapOffset
        )
        .clamped()
    }

    private var meterData: VUMeterDataModel {
        VUMeterDataModel(snapshot: snapshot)
    }

    var body: some View {
        VStack(spacing: 16) {
            HStack(alignment: .top, spacing: 16) {
                InputMeterBankView(
                    bank: meterData.input,
                    style: vuMeterStyle,
                    settings: displaySettings
                )
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                MonitorMeterBankView(
                    bank: meterData.monitor,
                    style: vuMeterStyle,
                    settings: displaySettings
                )
                    .frame(width: 320)
                    .frame(maxHeight: .infinity)
            }
            .frame(height: 220)

            OutputMeterBankView(
                bank: meterData.sonicSphere,
                style: vuMeterStyle,
                settings: displaySettings
            )
                .frame(maxWidth: .infinity, maxHeight: .infinity)
                .layoutPriority(1)

            vuOptionsTray
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
    }

    private var vuOptionsTray: some View {
        DisclosureTray(
            isExpanded: $vuOptionsExpanded,
            title: VUMeterSettingsTrayModel.title
        ) {
            VStack(alignment: .leading, spacing: 12) {
                vuStyleSelector
                LazyVGrid(
                    columns: [
                        GridItem(.flexible(), spacing: 10),
                        GridItem(.flexible(), spacing: 10),
                        GridItem(.flexible(), spacing: 10)
                    ],
                    alignment: .leading,
                    spacing: 10
                ) {
                    VUSliderSetting(
                        title: "0 VU Reference",
                        value: $referenceDbFS,
                        range: VUMeterDisplaySettings.referenceRange,
                        step: 1,
                        suffix: " dBFS"
                    )
                    VUSliderSetting(
                        title: "Meter Floor",
                        value: $meterMinimumDbFS,
                        range: VUMeterDisplaySettings.meterMinimumRange,
                        step: 6,
                        suffix: " dBFS"
                    )
                    vuResponseModeControl
                    VUSliderSetting(
                        title: "Monitor Trim",
                        value: $monitorTrimDb,
                        range: VUMeterDisplaySettings.trimRange,
                        step: 0.5,
                        suffix: " dB"
                    )
                    VUSliderSetting(
                        title: "Sonic Sphere Trim",
                        value: $sonicSphereTrimDb,
                        range: VUMeterDisplaySettings.trimRange,
                        step: 0.5,
                        suffix: " dB"
                    )
                    VUSliderSetting(
                        title: "Channel Label Gap",
                        value: $labelGapOffset,
                        range: VUMeterDisplaySettings.offsetRange,
                        step: 0.5,
                        suffix: ""
                    )
                    VUSliderSetting(
                        title: "VU Element Size",
                        value: $elementScaleOffset,
                        range: VUMeterDisplaySettings.offsetRange,
                        step: 0.5,
                        suffix: ""
                    )
                    VUSliderSetting(
                        title: "VU Size Ratio",
                        value: $maxSizeRatioOffset,
                        range: VUMeterDisplaySettings.offsetRange,
                        step: 0.5,
                        suffix: ""
                    )
                    VUSliderSetting(
                        title: "VU Outline Weight",
                        value: $outlineWeightOffset,
                        range: VUMeterDisplaySettings.offsetRange,
                        step: 0.5,
                        suffix: ""
                    )
                }
            }
        }
    }

    private var vuStyleSelector: some View {
        HStack(spacing: 10) {
            ForEach(VUMeterVisualStyle.allCases) { style in
                Button {
                    setVUMeterStyle(style)
                } label: {
                    VStack(alignment: .leading, spacing: 8) {
                        VUMeterStylePreview(style: style, settings: displaySettings)
                            .frame(height: 42)
                        Text(style.rawValue)
                            .font(.system(size: 12, weight: .bold))
                            .foregroundStyle(palette.text)
                            .lineLimit(1)
                        Text("\(style.shapeLabel) / \(style.motionLabel)")
                            .font(.system(size: 10, weight: .bold))
                            .foregroundStyle(palette.secondaryText)
                            .lineLimit(1)
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .padding(.vertical, 3)
                }
                .buttonStyle(OrbisonicButtonStyle(isActive: vuMeterStyle == style))
            }
        }
    }

    private var vuResponseModeControl: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack {
                Text("Response Mode")
                    .font(.system(size: 11, weight: .bold))
                    .foregroundStyle(palette.secondaryText)
                Spacer(minLength: 0)
                Text(responseMode.rawValue)
                    .font(.system(size: 11, weight: .bold, design: .monospaced))
                    .foregroundStyle(palette.text)
            }
            HStack(spacing: 6) {
                ForEach(VUMeterResponseMode.allCases) { mode in
                    Button(mode.rawValue) {
                        responseModeRawValue = mode.rawValue
                    }
                    .buttonStyle(OrbisonicButtonStyle(isActive: responseMode == mode))
                }
            }
        }
        .padding(10)
        .background(palette.panelAlt)
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
    }
}

struct RendererModeControl: View {
    let snapshot: TelemetrySnapshot
    @State private var selection: RendererMode = .automatic
    @State private var controlState = RendererControlState.unavailable
    @State private var pendingMode: RendererMode?
    @State private var commandError = ""

    var body: some View {
        WorkbenchPanel(title: "Mode") {
            Picker("", selection: Binding(
                get: { pendingMode ?? selection },
                set: { requestMode($0) }
            )) {
                ForEach(RendererMode.allCases, id: \.self) { mode in
                    Text(mode.displayName).tag(mode)
                }
            }
            .pickerStyle(.segmented)
            .disabled(!controlState.isAvailable || pendingMode != nil)
            .onAppear {
                selection = snapshot.rendererMode
                refreshControlState()
            }
            .onChange(of: snapshot.rendererID) { _ in
                selection = snapshot.rendererMode
                if let pendingMode, snapshot.rendererMode == pendingMode {
                    self.pendingMode = nil
                    refreshControlState()
                }
            }
            .onChange(of: snapshot.providerID) { _ in
                refreshControlState()
            }
            .labelsHidden()

            if let pendingMode {
                rendererMicroStatus("pending \(pendingMode.displayName)", color: VLC2SSDesign.warning)
            } else if controlState.restartRequired {
                rendererMicroStatus("restart required", color: VLC2SSDesign.warning)
            }

            if !commandError.isEmpty {
                Text(commandError)
                    .font(.system(size: 11, weight: .medium, design: .monospaced))
                    .foregroundStyle(VLC2SSDesign.danger)
                    .lineLimit(2)
                    .truncationMode(.middle)
            }
        }
        .frame(maxHeight: .infinity)
    }

    private func rendererMicroStatus(_ text: String, color: Color) -> some View {
        Text(text)
            .font(.system(size: 11, weight: .medium, design: .monospaced))
            .foregroundStyle(color)
            .lineLimit(1)
            .frame(maxWidth: .infinity, alignment: .leading)
    }

    private func refreshControlState() {
        guard !snapshot.providerID.isEmpty else {
            controlState = .unavailable
            return
        }
        let providerID = snapshot.providerID
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).getRendererMode()
                DispatchQueue.main.async {
                    if snapshot.providerID == providerID {
                        controlState = state
                    }
                }
            } catch {
                DispatchQueue.main.async {
                    if snapshot.providerID == providerID {
                        controlState = .unavailable
                    }
                }
            }
        }
    }

    private func requestMode(_ mode: RendererMode) {
        guard controlState.isAvailable, !snapshot.providerID.isEmpty else {
            return
        }
        AppLogger.shared.notice(category: "renderer-control", "Requesting renderer mode \(mode.pluginValue) for provider \(snapshot.providerID).")
        commandError = ""
        pendingMode = mode
        let providerID = snapshot.providerID
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let client = RendererControlClient(providerID: providerID)
                let setState = try client.setRendererMode(mode)
                let finalState = setState.restartRequired
                    ? try client.restartOutputIfRequired()
                    : setState
                AppLogger.shared.info(category: "renderer-control", "Renderer mode request completed: requested=\(mode.pluginValue) restartRequired=\(finalState.restartRequired).")
                DispatchQueue.main.async {
                    controlState = finalState
                    if !finalState.restartRequired || snapshot.rendererMode == mode {
                        pendingMode = nil
                    }
                }
            } catch {
                AppLogger.shared.error(category: "renderer-control", "Renderer mode request failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    commandError = error.localizedDescription
                    pendingMode = nil
                    refreshControlState()
                }
            }
        }
    }
}

struct InputMeterBankView: View {
    let bank: VUMeterBankData
    let style: VUMeterVisualStyle
    let settings: VUMeterDisplaySettings

    var body: some View {
        VUMeterPanel(
            title: bank.title,
            levels: bank.rawLevels,
            expectedCount: bank.expectedCount,
            style: style,
            settings: settings,
            signalRole: bank.role,
            isTelemetryBacked: bank.isTelemetryBacked,
            minHeight: 126,
            labelProvider: label(for:)
        )
        .frame(maxHeight: .infinity, alignment: .top)
    }

    private func label(for index: Int) -> String {
        index < bank.labels.count ? bank.labels[index] : "\(index + 1)"
    }
}

struct OutputMeterBankView: View {
    let bank: VUMeterBankData
    let style: VUMeterVisualStyle
    let settings: VUMeterDisplaySettings

    var body: some View {
        VUMeterPanel(
            title: bank.title,
            levels: bank.rawLevels,
            expectedCount: bank.expectedCount,
            style: style,
            settings: settings,
            signalRole: bank.role,
            isTelemetryBacked: bank.isTelemetryBacked,
            minHeight: 352,
            labelProvider: label(for:)
        )
    }

    private func label(for index: Int) -> String {
        index < bank.labels.count ? bank.labels[index] : "\(index + 1)"
    }
}

struct MonitorMeterBankView: View {
    let bank: VUMeterBankData
    let style: VUMeterVisualStyle
    let settings: VUMeterDisplaySettings

    var body: some View {
        VUMeterPanel(
            title: bank.title,
            levels: bank.rawLevels,
            expectedCount: bank.expectedCount,
            style: style,
            settings: settings,
            signalRole: bank.role,
            isTelemetryBacked: bank.isTelemetryBacked,
            minHeight: 126,
            labelProvider: label(for:)
        )
    }

    private func label(for index: Int) -> String {
        index < bank.labels.count ? bank.labels[index] : "\(index + 1)"
    }
}

private struct VUSliderSetting: View {
    @Environment(\.orbisonicPalette) private var palette

    let title: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    let step: Double
    let suffix: String

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack {
                Text(title)
                    .font(.system(size: 11, weight: .bold))
                    .foregroundStyle(palette.secondaryText)
                    .lineLimit(1)
                Spacer(minLength: 0)
                Text(displayValue)
                    .font(.system(size: 11, weight: .bold, design: .monospaced))
                    .foregroundStyle(palette.text)
                    .lineLimit(1)
            }
            Slider(value: $value, in: range, step: step)
                .tint(palette.accent)
        }
        .padding(10)
        .background(palette.panelAlt)
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
    }

    private var displayValue: String {
        if suffix.contains("dB") {
            return String(format: "%.1f%@", value, suffix)
        }
        return String(format: "%+.1f", value)
    }
}
