import SwiftUI
import VLC2SSGUICore

struct SettingsTabView: View {
    @Environment(\.orbisonicPalette) private var palette

    let snapshot: TelemetrySnapshot
    let activeProfile: ActiveProfile
    let outputDevices: [OutputSoundDevice]
    let setProductionOutputDeviceID: (String) -> Void
    let setMonitorOutputDeviceID: (String) -> Void
    let productionProbeResult: RendererProductionProbeResult?
    @Binding var selectedThemeID: String

    @State private var rendererExpanded = false
    @State private var outputsExpanded = false
    @State private var themeExpanded = false
    @State private var launcherExpanded = false
    @State private var launcherState = VLC2SSVLCLauncher().discover()
    @State private var isLaunchingVLC = false

    private var sonicSpherePickerDevices: [OutputSoundDevice] {
        pickerDevices(
            baseDevices: [OutputSoundDevice.notSet] + outputDevices.filter { !$0.isSystemDefault },
            selectedID: activeProfile.productionCoreAudioDeviceUID,
            snapshot: activeProfile.productionCoreAudioDeviceNameSnapshot
        )
    }

    private var monitorPickerDevices: [OutputSoundDevice] {
        pickerDevices(
            baseDevices: outputDevices,
            selectedID: activeProfile.monitorCoreAudioDeviceUID,
            snapshot: activeProfile.monitorCoreAudioDeviceNameSnapshot
        )
    }

    private var productionOutputDisplayName: String {
        displayDeviceName(
            OutputSoundDeviceResolver.displayName(
                selectedDeviceID: activeProfile.productionCoreAudioDeviceUID,
                nameSnapshot: activeProfile.productionCoreAudioDeviceNameSnapshot,
                devices: outputDevices
            )
        )
    }

    private var monitorOutputDisplayName: String {
        displayDeviceName(
            OutputSoundDeviceResolver.displayName(
                selectedDeviceID: activeProfile.monitorCoreAudioDeviceUID,
                nameSnapshot: activeProfile.monitorCoreAudioDeviceNameSnapshot,
                devices: outputDevices
            )
        )
    }

    private var selectedScheme: OrbisonicColorScheme {
        OrbisonicColorScheme.from(rawValue: selectedThemeID)
    }

    private var autoOutputState: AutoOutputCoordinatorState {
        AutoOutputCoordinator.evaluate(
            launcherState: launcherState,
            profile: activeProfile,
            snapshot: snapshot,
            productionProbe: productionProbeResult
        )
    }

    private var rendererDisplayName: String {
        VLC2SSDisplayText.value(snapshot.rendererID.isEmpty ? activeProfile.rendererID : snapshot.rendererID)
    }

    private var inputLayoutDisplayName: String {
        VLC2SSDisplayText.value(snapshot.inputLayoutName)
    }

    private var backendDisplayName: String {
        VLC2SSDisplayText.value(snapshot.backendName)
    }

    private var sampleRateDisplay: String {
        snapshot.sampleRate == 0 ? VLC2SSDisplayText.placeholder : "\(snapshot.sampleRate) Hz"
    }

    private var inputChannelDisplay: String {
        snapshot.inputChannelCount == 0 ? VLC2SSDisplayText.placeholder : "\(snapshot.inputChannelCount)"
    }

    private var outputChannelDisplay: String {
        let count = snapshot.outputChannelCount == 0 ? Int(activeProfile.productionOutputChannelCount) : Int(snapshot.outputChannelCount)
        return count == 0 ? VLC2SSDisplayText.placeholder : "\(count)"
    }

    private var monitorDownmixDisplay: String {
        let policy = snapshot.monitorDownmixPolicy.isEmpty ? activeProfile.monitorDownmixPolicy : snapshot.monitorDownmixPolicy
        if policy == ActiveProfile.monitorDownmixPolicyID {
            return ActiveProfile.monitorDownmixPolicyDisplayName
        }
        return VLC2SSDisplayText.value(policy)
    }

    var body: some View {
        ScrollView(.vertical) {
            VStack(spacing: 16) {
                rendererTray
                    .frame(maxWidth: .infinity)
                outputsTray
                    .frame(maxWidth: .infinity)
                themeTray
                    .frame(maxWidth: .infinity)
                launcherTray
                    .frame(maxWidth: .infinity)
            }
            .frame(maxWidth: .infinity, alignment: .top)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
        .scrollContentBackground(.hidden)
        .onAppear {
            launcherState = VLC2SSVLCLauncher().discover()
        }
    }

    private var outputsTray: some View {
        DisclosureTray(
            isExpanded: $outputsExpanded,
            title: "Outputs"
        ) {
            HStack(alignment: .top, spacing: 12) {
                OutputDestinationCard(title: "Output 1: Listen locally") {
                    OutputDeviceMenuRow(label: "Device") {
                        OrbisonicMenuPicker(
                            title: "Output 1: Listen locally Device",
                            selectedID: Binding(
                                get: { activeProfile.monitorCoreAudioDeviceUID },
                                set: { setMonitorOutputDeviceID($0) }
                            ),
                            options: monitorPickerDevices.map { device in
                                OrbisonicMenuOption(id: device.id, title: displayDeviceName(device.name))
                            }
                        )
                    }
                }

                OutputDestinationCard(title: "Output 2: Sonic Sphere") {
                    OutputDeviceMenuRow(label: "Device") {
                        OrbisonicMenuPicker(
                            title: "Output 2: Sonic Sphere Device",
                            selectedID: Binding(
                                get: { activeProfile.productionCoreAudioDeviceUID },
                                set: { setProductionOutputDeviceID($0) }
                            ),
                            options: sonicSpherePickerDevices.map { device in
                                OrbisonicMenuOption(id: device.id, title: displayDeviceName(device.name))
                            }
                        )
                    }
                    Text(autoOutputState.blockingReason)
                        .font(.system(size: 11, weight: .semibold))
                        .foregroundStyle(autoOutputState.sonicSphereAvailable ? palette.live : palette.secondaryText)
                        .lineLimit(2)
                        .fixedSize(horizontal: false, vertical: true)
                }
            }
        }
    }

    private var rendererTray: some View {
        DisclosureTray(
            isExpanded: $rendererExpanded,
            title: "Renderer"
        ) {
            LazyVGrid(
                columns: [
                    GridItem(.flexible(), spacing: 12),
                    GridItem(.flexible(), spacing: 12)
                ],
                alignment: .leading,
                spacing: 12
            ) {
                RendererModeControl(snapshot: snapshot)
                    .frame(minHeight: 156)

                RendererFactsPanel(title: "Input", rows: [
                    RendererFact(label: "Layout", value: inputLayoutDisplayName),
                    RendererFact(label: "Channels", value: inputChannelDisplay),
                    RendererFact(label: "Sample Rate", value: sampleRateDisplay),
                    RendererFact(label: "Backend", value: backendDisplayName)
                ])

                RendererFactsPanel(title: "Output 1 Listen Locally", rows: [
                    RendererFact(label: "Renderer", value: "Stereo downmix"),
                    RendererFact(label: "Device", value: monitorOutputDisplayName),
                    RendererFact(label: "Downmix", value: monitorDownmixDisplay),
                    RendererFact(label: "Channels", value: "2")
                ])

                RendererFactsPanel(title: "Output 2 Sonic Sphere", rows: [
                    RendererFact(label: "Renderer", value: rendererDisplayName),
                    RendererFact(label: "Device", value: productionOutputDisplayName),
                    RendererFact(label: "Channels", value: outputChannelDisplay),
                    RendererFact(label: "Sample Rate", value: sampleRateDisplay)
                ])
            }
        }
    }

    private struct OutputDestinationCard<Content: View>: View {
        @Environment(\.orbisonicPalette) private var palette

        let title: String
        @ViewBuilder var content: Content

        var body: some View {
            VStack(alignment: .leading, spacing: 10) {
                Text(title)
                    .font(.system(size: 12, weight: .bold))
                    .foregroundStyle(palette.text)
                    .lineLimit(1)
                content
            }
            .padding(12)
            .frame(maxWidth: .infinity, alignment: .topLeading)
            .background(palette.panelAlt)
            .overlay(
                RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                    .stroke(palette.stroke, lineWidth: 1)
            )
            .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
        }
    }

    private struct OutputDeviceMenuRow<Content: View>: View {
        @Environment(\.orbisonicPalette) private var palette

        let label: String
        @ViewBuilder var content: Content

        var body: some View {
            HStack(spacing: 12) {
                Text(label)
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(palette.secondaryText)
                    .frame(width: 64, alignment: .leading)
                content
                    .frame(maxWidth: .infinity)
            }
        }
    }

    private struct RendererFact: Identifiable {
        let label: String
        let value: String

        var id: String { label }
    }

    private struct RendererFactsPanel: View {
        let title: String
        let rows: [RendererFact]

        var body: some View {
            WorkbenchPanel(title: title) {
                VStack(spacing: 8) {
                    ForEach(rows) { row in
                        SettingRow(label: row.label, value: row.value)
                    }
                }
            }
            .frame(minHeight: 156)
        }
    }

    private var themeTray: some View {
        DisclosureTray(
            isExpanded: $themeExpanded,
            title: "Theme"
        ) {
            VStack(alignment: .leading, spacing: 8) {
                Text("BUILT IN")
                    .font(.system(size: 10, weight: .bold))
                    .foregroundStyle(palette.secondaryText)

                LazyVGrid(columns: [
                    GridItem(.flexible(), spacing: 8),
                    GridItem(.flexible(), spacing: 8)
                ], spacing: 8) {
                    ForEach(OrbisonicColorScheme.allCases) { scheme in
                        ThemeLibraryButton(
                            scheme: scheme,
                            isSelected: selectedScheme == scheme
                        ) {
                            VLC2SSDesign.activeSchemeID = scheme.rawValue
                            selectedThemeID = scheme.rawValue
                        }
                    }
                }
            }
        }
    }

    private var launcherTray: some View {
        DisclosureTray(
            isExpanded: $launcherExpanded,
            title: "VLC2SS"
        ) {
            VStack(alignment: .leading, spacing: 10) {
                HStack(spacing: 10) {
                    Button {
                        launchVLC()
                    } label: {
                        Text(isLaunchingVLC ? "Starting" : autoOutputState.startButtonTitle)
                            .frame(width: 126)
                    }
                    .buttonStyle(OrbisonicButtonStyle(isActive: autoOutputState.isRunning))
                    .disabled(isLaunchingVLC || launcherState.launchTarget == nil || autoOutputState.isRunning)

                    Button("Refresh") {
                        launcherState = VLC2SSVLCLauncher().discover()
                    }
                    .buttonStyle(OrbisonicButtonStyle())

                    Spacer(minLength: 0)
                }

                SettingRow(label: "Status", value: isLaunchingVLC ? "starting" : autoOutputState.primaryStatus)
                SettingRow(label: "Output 1", value: autoOutputState.localMonitorAvailable ? "local monitor active" : "ready")
                SettingRow(label: "Output 2", value: autoOutputState.sonicSphereAvailable ? "Sonic Sphere active" : autoOutputState.blockingReason)
                SettingRow(label: "Target", value: launcherState.launchTarget?.displayPath ?? VLC2SSDisplayText.placeholder)
            }
        }
    }

    private func launchVLC(outputMode: VLC2SSOutputMode = .safeAttach) {
        guard let target = launcherState.launchTarget else {
            launcherState = .unavailable(VLC2SSVLCLauncherError.noMatchingTarget.errorDescription ?? "VLC 3.0.23 package missing")
            return
        }
        isLaunchingVLC = true
        DispatchQueue.global(qos: .userInitiated).async {
            let nextState = VLC2SSVLCLauncher().launch(target, outputMode: outputMode)
            DispatchQueue.main.async {
                isLaunchingVLC = false
                launcherState = nextState
            }
        }
    }

    private func pickerDevices(
        baseDevices: [OutputSoundDevice],
        selectedID: String,
        snapshot: String
    ) -> [OutputSoundDevice] {
        var devices: [OutputSoundDevice] = []
        for device in baseDevices where !devices.contains(where: { $0.id == device.id }) {
            devices.append(device)
        }
        if selectedID.isEmpty || devices.contains(where: { $0.id == selectedID }) {
            return devices
        }
        let fallbackName = OutputSoundDeviceResolver.displayName(
            selectedDeviceID: selectedID,
            nameSnapshot: snapshot,
            devices: outputDevices
        )
        return devices + [OutputSoundDevice(id: selectedID, name: fallbackName)]
    }

    private func displayDeviceName(_ name: String) -> String {
        VLC2SSDisplayText.outputDevice(name)
    }
}

struct ThemeLibraryButton: View {
    @Environment(\.orbisonicPalette) private var palette

    let scheme: OrbisonicColorScheme
    let isSelected: Bool
    let action: () -> Void

    private var previewPalette: OrbisonicPalette {
        scheme.palette
    }

    var body: some View {
        Button(action: action) {
            HStack(spacing: 10) {
                VStack(alignment: .leading, spacing: 3) {
                    Text(scheme.name)
                        .font(.system(size: 12, weight: .bold))
                        .foregroundStyle(palette.text)
                        .lineLimit(1)
                    Text(scheme.subtitle)
                        .font(.system(size: 10, weight: .bold))
                        .foregroundStyle(palette.secondaryText)
                        .lineLimit(1)
                }
                Spacer(minLength: 0)
                HStack(spacing: 4) {
                    swatch(previewPalette.backgroundTop)
                    swatch(previewPalette.panel)
                    swatch(previewPalette.accent)
                    swatch(previewPalette.accentSecondary)
                    swatch(previewPalette.live)
                }
            }
            .frame(maxWidth: .infinity, alignment: .leading)
            .padding(.vertical, 4)
        }
        .buttonStyle(OrbisonicButtonStyle(isActive: isSelected, accent: previewPalette.accent))
    }

    private func swatch(_ color: Color) -> some View {
        RoundedRectangle(cornerRadius: 4, style: .continuous)
            .fill(color)
            .frame(width: 18, height: 22)
            .overlay(
                RoundedRectangle(cornerRadius: 4, style: .continuous)
                    .stroke(Color.white.opacity(0.18), lineWidth: 1)
            )
    }
}

struct OrbisonicMenuOption: Identifiable, Equatable {
    let id: String
    let title: String
}

struct OrbisonicMenuPicker: View {
    @Environment(\.orbisonicPalette) private var palette

    let title: String
    @Binding var selectedID: String
    let options: [OrbisonicMenuOption]

    private var selectedTitle: String {
        VLC2SSDisplayText.value(options.first(where: { $0.id == selectedID })?.title ?? "")
    }

    var body: some View {
        Menu {
            ForEach(options) { option in
                Button {
                    selectedID = option.id
                } label: {
                    Text(option.title)
                }
            }
        } label: {
            HStack(spacing: 8) {
                Text(selectedTitle)
                    .font(.system(size: 12, weight: .bold, design: .monospaced))
                    .lineLimit(1)
                    .truncationMode(.middle)
                Spacer(minLength: 0)
                Image(systemName: "chevron.up.chevron.down")
                    .font(.system(size: 10, weight: .bold))
                    .foregroundStyle(palette.accent)
            }
            .frame(maxWidth: .infinity, alignment: .leading)
        }
        .buttonStyle(OrbisonicButtonStyle(isActive: true))
        .accessibilityLabel(title)
        .accessibilityValue(selectedTitle)
    }
}

struct OutputRouteSettingsSection<Content: View>: View {
    @Environment(\.orbisonicPalette) private var palette

    let title: String
    let content: Content

    init(title: String, @ViewBuilder content: () -> Content) {
        self.title = title
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title)
                .font(.system(size: 12, weight: .bold))
                .foregroundStyle(palette.text)
                .frame(maxWidth: .infinity, alignment: .leading)
            content
        }
    }
}

struct RendererTableView: View {
    let entries: [RendererEntry]
    @Binding var selectedRendererID: String?

    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 10) {
                TableHeader("Renderer", width: 210)
                TableHeader("Family", width: 110)
                TableHeader("Ch", width: 56)
                TableHeader("Out", width: 56)
                TableHeader("LFE", width: 56)
                TableHeader("State", width: 190)
                Spacer(minLength: 0)
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 8)
            .background(VLC2SSDesign.panelAlt)

            LazyVStack(spacing: 0) {
                ForEach(entries) { entry in
                    Button {
                        selectedRendererID = entry.id
                    } label: {
                        RendererTableRow(
                            entry: entry,
                            isSelected: selectedRendererID == entry.id
                        )
                    }
                    .buttonStyle(.plain)
                }
            }
        }
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                .stroke(VLC2SSDesign.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
    }
}

private struct RendererTableRow: View {
    let entry: RendererEntry
    let isSelected: Bool

    var body: some View {
        HStack(spacing: 10) {
            Text(entry.id)
                .frame(width: 210, alignment: .leading)
            Text(entry.family)
                .frame(width: 110, alignment: .leading)
            Text(entry.channelCount.map(String.init) ?? "-")
                .frame(width: 56, alignment: .leading)
            Text(entry.outputCount.map(String.init) ?? "-")
                .frame(width: 56, alignment: .leading)
            Text(entry.lfeOutputIndex.map(String.init) ?? "-")
                .frame(width: 56, alignment: .leading)
            Text(entry.validationState.displayName)
                .foregroundStyle(validationColor(entry.validationState))
                .frame(width: 190, alignment: .leading)
            Spacer(minLength: 0)
        }
        .font(.system(size: 12, weight: .medium, design: .monospaced))
        .foregroundStyle(VLC2SSDesign.text)
        .padding(.vertical, 6)
        .padding(.horizontal, 10)
        .background(isSelected ? VLC2SSDesign.purple.opacity(0.22) : Color.clear)
    }

    private func validationColor(_ state: RendererValidationState) -> Color {
        switch state {
        case .valid:
            return VLC2SSDesign.live
        case .warning:
            return VLC2SSDesign.warning
        case .invalid:
            return VLC2SSDesign.danger
        }
    }
}

private struct TableHeader: View {
    let label: String
    let width: CGFloat

    init(_ label: String, width: CGFloat) {
        self.label = label
        self.width = width
    }

    var body: some View {
        Text(label)
            .font(.system(size: 10, weight: .bold, design: .monospaced))
            .foregroundStyle(VLC2SSDesign.secondaryText)
            .frame(width: width, alignment: .leading)
    }
}

struct SettingRow: View {
    @Environment(\.orbisonicPalette) private var palette

    let label: String
    let value: String

    var body: some View {
        HStack(spacing: 12) {
            Text(label)
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(palette.secondaryText)
                .frame(width: 88, alignment: .leading)
            Text(value)
                .font(.system(size: 12, weight: .medium, design: .monospaced))
                .foregroundStyle(palette.text)
                .lineLimit(1)
                .truncationMode(.middle)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
        .padding(.vertical, 6)
        .padding(.horizontal, 8)
        .background(palette.panelAlt)
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
    }
}
