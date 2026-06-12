import AppKit
import SwiftUI
import VLC2SSGUICore

private enum OperatorTab: String, CaseIterable {
    case main = "Main"
    case settings = "Settings"
    case diagnostics = "Diagnostics"
}

struct RootView: View {
    @StateObject private var poller = TelemetryPoller()
    @AppStorage("vlc2ss.theme") private var selectedThemeID = OrbisonicColorScheme.defaultScheme.rawValue
    @State private var selectedTab: OperatorTab = .main
    @State private var inventory = RendererInventoryResult.empty
    @State private var providerOverride = ""
    @State private var outputDevices = [OutputSoundDevice.systemDefault]
    @State private var activeProfile = ActiveProfile.standard
    @State private var activeProfileControlState = RendererControlState.unavailable
    @State private var activeProfileControlMessage = "not checked"
    @State private var isApplyingActiveProfile = false
    @State private var isRestartingOutput = false
    @State private var productionProbeResult: RendererProductionProbeResult?
    @State private var productionProbeMessage = "not checked"
    @State private var isProbingProductionRoute = false
    @State private var lastAutoProductionProbeSignature = ""
    @State private var lastAutoProductionActivationSignature = ""
    @State private var monitorProbeResult: RendererProductionProbeResult?
    @State private var monitorProbeMessage = "not checked"
    @State private var isProbingMonitorRoute = false
    @State private var routeTestResult: RendererRouteTestResult?
    @State private var routeTestMessage = "not checked"
    @State private var isRunningRouteTest = false
    @State private var backendDiagnosticsResult: RendererBackendDiagnosticsResult?
    @State private var backendDiagnosticsMessage = "not checked"
    @State private var isQueryingBackendDiagnostics = false

    private let activeProfileStore = ActiveProfileStore()
    private let runtimeInfo = VLC2SSRuntimeInfo.current

    private var selectedColorScheme: OrbisonicColorScheme {
        OrbisonicColorScheme.from(rawValue: selectedThemeID)
    }

    var body: some View {
        let palette = selectedColorScheme.palette

        VStack(spacing: 16) {
            tabRibbon
            HStack(alignment: .top, spacing: 16) {
                SignalPathPanel(
                    snapshot: poller.snapshot,
                    activeProfile: activeProfile,
                    signalPathDisplay: signalPathDisplay
                )
                    .frame(width: 332)

                VLC2SSWorkspaceStage {
                    selectedWorkspace
                }
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
            }
            .frame(maxWidth: .infinity, maxHeight: .infinity)
        }
        .padding(16)
        .background(palette.backgroundGradient)
        .foregroundStyle(palette.text)
        .accessibilityIdentifier("vlc2ss.root")
        .orbisonicPalette(palette)
        .onAppear {
            normalizeSelectedThemeID()
            VLC2SSDesign.activeSchemeID = selectedThemeID
            refreshOutputDevices()
            loadActiveProfile()
            refreshInventory()
            refreshActiveProfileControlState()
            poller.start()
        }
        .onChange(of: selectedThemeID) { nextThemeID in
            let normalized = OrbisonicColorScheme.normalizedRawValue(nextThemeID)
            if normalized != nextThemeID {
                selectedThemeID = normalized
            }
            VLC2SSDesign.activeSchemeID = normalized
        }
        .onChange(of: poller.snapshot.providerID) { _ in
            refreshActiveProfileControlState()
            runAutoOutputCoordinator()
        }
        .onChange(of: poller.snapshot.sequence) { _ in
            runAutoOutputCoordinator()
        }
    }

    @ViewBuilder
    private var selectedWorkspace: some View {
        switch selectedTab {
        case .main:
            MainTabView(
                snapshot: poller.snapshot,
                vuMeterStyle: activeProfile.vuMeterStyle,
                setVUMeterStyle: setVUMeterStyle
            )
        case .settings:
            SettingsTabView(
                snapshot: poller.snapshot,
                activeProfile: activeProfile,
                outputDevices: outputDevices,
                setProductionOutputDeviceID: setProductionOutputDeviceID,
                setMonitorOutputDeviceID: setMonitorOutputDeviceID,
                productionProbeResult: productionProbeResult,
                selectedThemeID: $selectedThemeID
            )
        case .diagnostics:
            DiagnosticsTabView(
                snapshot: poller.snapshot,
                inventory: inventory,
                activeProfile: activeProfile,
                activeProfilePath: activeProfileStore.profileURL.path,
                runtimeInfo: runtimeInfo,
                providerID: poller.snapshot.providerID,
                routeTestResult: routeTestResult,
                routeTestMessage: routeTestMessage,
                isRunningRouteTest: isRunningRouteTest,
                refreshInventory: refreshInventory,
                runRouteTest: runRouteTest
            )
        }
    }

    private var tabRibbon: some View {
        let palette = selectedColorScheme.palette

        return HStack(spacing: 10) {
            VLC2SSBrandBlock()
            Spacer()
            ForEach(OperatorTab.allCases, id: \.self) { tab in
                Button {
                    selectedTab = tab
                } label: {
                    Text(tab.rawValue)
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundStyle(selectedTab == tab ? palette.text : palette.secondaryText)
                        .frame(width: 126, height: 34)
                        .background(selectedTab == tab ? palette.accent.opacity(0.28) : Color.clear)
                        .overlay(
                            RoundedRectangle(cornerRadius: 7)
                                .stroke(selectedTab == tab ? palette.accent : palette.stroke, lineWidth: 1)
                        )
                        .contentShape(RoundedRectangle(cornerRadius: 7, style: .continuous))
                }
                .buttonStyle(.plain)
                .accessibilityIdentifier("vlc2ss.tab.\(tab.rawValue.lowercased())")
            }
        }
        .frame(height: 36)
    }

    private func normalizeSelectedThemeID() {
        let normalized = OrbisonicColorScheme.normalizedRawValue(selectedThemeID)
        if normalized != selectedThemeID {
            selectedThemeID = normalized
        }
    }

    private func loadActiveProfile() {
        do {
            activeProfile = try activeProfileStore.loadOrCreateDefault(devices: outputDevices)
            AppLogger.shared.info(category: "active-profile", "Loaded active profile at \(activeProfileStore.profileURL.path).")
        } catch {
            activeProfile = activeProfileStore.load(devices: outputDevices)
            AppLogger.shared.warning(category: "active-profile", "Active profile load failed; using defaults: \(error.localizedDescription)")
        }
    }

    private func refreshInventory() {
        inventory = RendererInventory().load()
        if let error = inventory.error {
            AppLogger.shared.warning(category: "renderer-inventory", "Renderer inventory refresh completed with error: \(error)")
        } else {
            AppLogger.shared.info(category: "renderer-inventory", "Renderer inventory refreshed: \(inventory.entries.count) renderers.")
        }
    }

    private var signalPathDisplay: SignalPathDisplay {
        SignalPathDisplay.make(
            profile: activeProfile,
            devices: outputDevices
        )
    }

    private func setProductionOutputDeviceID(_ id: String) {
        let nextProfile = activeProfile.updatingProductionDevice(id: id, devices: outputDevices)
        persistActiveProfile(nextProfile)
    }

    private func setMonitorEnabled(_ isEnabled: Bool) {
        let nextProfile = activeProfile.updatingMonitorEnabled(isEnabled)
        persistActiveProfile(nextProfile)
    }

    private func setMonitorOutputDeviceID(_ id: String) {
        let nextProfile = activeProfile.updatingMonitorDevice(id: id, devices: outputDevices)
        persistActiveProfile(nextProfile)
    }

    private func setVUMeterStyle(_ style: VUMeterVisualStyle) {
        let nextProfile = activeProfile.updatingVUMeterStyle(style)
        persistActiveProfile(nextProfile)
    }

    private func persistActiveProfile(_ nextProfile: ActiveProfile) {
        do {
            let normalized = nextProfile.normalizedForCurrentDefaults(devices: outputDevices)
            try activeProfileStore.save(normalized)
            activeProfile = normalized
            productionProbeResult = nil
            productionProbeMessage = poller.snapshot.providerID.isEmpty ? "no provider" : "probe required"
            lastAutoProductionProbeSignature = ""
            lastAutoProductionActivationSignature = ""
            AppLogger.shared.info(category: "active-profile", "Saved active profile at \(activeProfileStore.profileURL.path).")
            activeProfileControlMessage = poller.snapshot.providerID.isEmpty ? "no provider" : "saved locally"
            runAutoOutputCoordinator()
        } catch {
            AppLogger.shared.error(category: "active-profile", "Active profile save failed: \(error.localizedDescription)")
            activeProfileControlMessage = error.localizedDescription
        }
    }

    private func refreshOutputDevices() {
        outputDevices = OutputSoundDeviceInventory.load()
    }

    private func refreshActiveProfileControlState() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            activeProfileControlState = .unavailable
            activeProfileControlMessage = "no provider"
            productionProbeResult = nil
            productionProbeMessage = "no provider"
            lastAutoProductionProbeSignature = ""
            lastAutoProductionActivationSignature = ""
            monitorProbeResult = nil
            monitorProbeMessage = "no provider"
            routeTestResult = nil
            routeTestMessage = "no provider"
            backendDiagnosticsResult = nil
            backendDiagnosticsMessage = "no provider"
            return
        }
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).getRendererMode()
                DispatchQueue.main.async {
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        activeProfileControlMessage = state.restartRequired ? "restart required" : "ready"
                    }
                }
            } catch {
                DispatchQueue.main.async {
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = .unavailable
                        activeProfileControlMessage = error.localizedDescription
                    }
                }
            }
        }
    }

    private func runAutoOutputCoordinator() {
        let state = AutoOutputCoordinator.evaluate(
            launcherState: .unavailable(""),
            profile: activeProfile,
            snapshot: poller.snapshot,
            productionProbe: productionProbeResult
        )
        let signature = [
            poller.snapshot.providerID,
            activeProfile.productionCoreAudioDeviceUID,
            "\(activeProfile.productionOutputChannelStart)",
            "\(activeProfile.productionOutputChannelCount)"
        ].joined(separator: "|")
        switch state.action {
        case .probeProduction:
            guard !signature.isEmpty,
                  signature != lastAutoProductionProbeSignature,
                  !isProbingProductionRoute else {
                return
            }
            lastAutoProductionProbeSignature = signature
            probeProductionRoute()
        case .activateProduction:
            guard !signature.isEmpty,
                  signature != lastAutoProductionActivationSignature else {
                return
            }
            lastAutoProductionActivationSignature = signature
            activateProductionRoute()
        default:
            return
        }
    }

    private func applyActiveProfile() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            activeProfileControlState = .unavailable
            activeProfileControlMessage = "no provider"
            return
        }
        isApplyingActiveProfile = true
        activeProfileControlMessage = "applying"
        AppLogger.shared.notice(category: "active-profile", "Applying active profile to provider \(providerID).")
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).reloadActiveProfile()
                AppLogger.shared.info(category: "active-profile", "Active profile applied: restartRequired=\(state.restartRequired).")
                DispatchQueue.main.async {
                    isApplyingActiveProfile = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        activeProfileControlMessage = state.restartRequired ? "restart required" : "applied"
                    }
                }
            } catch {
                AppLogger.shared.error(category: "active-profile", "Active profile apply failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    isApplyingActiveProfile = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = .unavailable
                        activeProfileControlMessage = error.localizedDescription
                    }
                }
            }
        }
    }

    private func restartOutputIfRequired() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            activeProfileControlState = .unavailable
            activeProfileControlMessage = "no provider"
            return
        }
        isRestartingOutput = true
        activeProfileControlMessage = "restarting"
        AppLogger.shared.notice(category: "active-profile", "Requesting output restart for provider \(providerID).")
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).restartOutputIfRequired()
                AppLogger.shared.info(category: "active-profile", "Output restart request completed: restartRequested=\(state.restartRequested).")
                DispatchQueue.main.async {
                    isRestartingOutput = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        activeProfileControlMessage = state.restartRequested ? "restart requested" : "ready"
                    }
                }
            } catch {
                AppLogger.shared.error(category: "active-profile", "Output restart request failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    isRestartingOutput = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlMessage = error.localizedDescription
                        refreshActiveProfileControlState()
                    }
                }
            }
        }
    }

    private func probeProductionRoute() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            productionProbeResult = nil
            productionProbeMessage = "no provider"
            return
        }
        isProbingProductionRoute = true
        productionProbeMessage = "probing"
        AppLogger.shared.notice(
            category: "production-probe",
            "Requesting production route probe for provider \(providerID)."
        )
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).probeProductionRoute()
                AppLogger.shared.info(
                    category: "production-probe",
                    "Production route probe result: \(state.productionProbeResult?.state ?? "unavailable")."
                )
                DispatchQueue.main.async {
                    isProbingProductionRoute = false
                    if poller.snapshot.providerID == providerID {
                        let probeResult = state.productionProbeResult
                        let gateDecision = VLC2SSPhysicalOutputProbeGate.evaluate(
                            profile: activeProfile,
                            probe: probeResult
                        )
                        activeProfileControlState = state
                        productionProbeResult = probeResult
                        productionProbeMessage = gateDecision.message
                        runAutoOutputCoordinator()
                    }
                }
            } catch {
                AppLogger.shared.error(category: "production-probe", "Production route probe failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    isProbingProductionRoute = false
                    if poller.snapshot.providerID == providerID {
                        productionProbeResult = nil
                        productionProbeMessage = error.localizedDescription
                    }
                }
            }
        }
    }

    private func activateProductionRoute() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            return
        }
        AppLogger.shared.notice(
            category: "production-activation",
            "Requesting automatic production route activation for provider \(providerID)."
        )
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).activateProductionRoute()
                AppLogger.shared.info(
                    category: "production-activation",
                    "Production activation request completed: restartRequested=\(state.restartRequested)."
                )
                DispatchQueue.main.async {
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        if let probeResult = state.productionProbeResult {
                            productionProbeResult = probeResult
                            let gateDecision = VLC2SSPhysicalOutputProbeGate.evaluate(
                                profile: activeProfile,
                                probe: probeResult
                            )
                            productionProbeMessage = gateDecision.message
                        }
                        activeProfileControlMessage = state.restartRequested ? "activation requested" : "ready"
                    }
                }
            } catch {
                AppLogger.shared.error(category: "production-activation", "Production activation failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlMessage = error.localizedDescription
                    }
                }
            }
        }
    }

    private func probeMonitorRoute() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            monitorProbeResult = nil
            monitorProbeMessage = "no provider"
            return
        }
        isProbingMonitorRoute = true
        monitorProbeMessage = "probing"
        AppLogger.shared.notice(
            category: "monitor-probe",
            "Requesting monitor route probe for provider \(providerID)."
        )
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).probeMonitorRoute()
                AppLogger.shared.info(
                    category: "monitor-probe",
                    "Monitor route probe result: \(state.monitorProbeResult?.state ?? "unavailable")."
                )
                DispatchQueue.main.async {
                    isProbingMonitorRoute = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        monitorProbeResult = state.monitorProbeResult
                        monitorProbeMessage = state.monitorProbeResult?.displayState ?? "ready"
                    }
                }
            } catch {
                AppLogger.shared.error(category: "monitor-probe", "Monitor route probe failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    isProbingMonitorRoute = false
                    if poller.snapshot.providerID == providerID {
                        monitorProbeResult = nil
                        monitorProbeMessage = error.localizedDescription
                    }
                }
            }
        }
    }

    private func runRouteTest(_ target: RendererRouteTestTarget) {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            routeTestResult = nil
            routeTestMessage = "no provider"
            return
        }
        isRunningRouteTest = true
        routeTestMessage = "testing"
        AppLogger.shared.notice(
            category: "route-test",
            "Requesting route test \(target.commandValue) for provider \(providerID)."
        )
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).runRouteTest(target)
                AppLogger.shared.info(
                    category: "route-test",
                    "Route test result: \(state.routeTestResult?.state ?? "unavailable")."
                )
                DispatchQueue.main.async {
                    isRunningRouteTest = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        routeTestResult = state.routeTestResult
                        routeTestMessage = state.routeTestResult?.displayState ?? "ready"
                    }
                }
            } catch {
                AppLogger.shared.error(category: "route-test", "Route test failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    isRunningRouteTest = false
                    if poller.snapshot.providerID == providerID {
                        routeTestResult = nil
                        routeTestMessage = error.localizedDescription
                    }
                }
            }
        }
    }

    private func queryBackendDiagnostics() {
        let providerID = poller.snapshot.providerID
        guard !providerID.isEmpty else {
            backendDiagnosticsResult = nil
            backendDiagnosticsMessage = "no provider"
            return
        }
        isQueryingBackendDiagnostics = true
        backendDiagnosticsMessage = "querying"
        AppLogger.shared.notice(
            category: "backend-diagnostics",
            "Requesting backend diagnostics for provider \(providerID)."
        )
        DispatchQueue.global(qos: .userInitiated).async {
            do {
                let state = try RendererControlClient(providerID: providerID).backendDiagnostics()
                AppLogger.shared.info(
                    category: "backend-diagnostics",
                    "Backend diagnostics result: \(state.backendDiagnosticsResult?.state ?? "unavailable")."
                )
                DispatchQueue.main.async {
                    isQueryingBackendDiagnostics = false
                    if poller.snapshot.providerID == providerID {
                        activeProfileControlState = state
                        backendDiagnosticsResult = state.backendDiagnosticsResult
                        backendDiagnosticsMessage = state.backendDiagnosticsResult?.displayState ?? "ready"
                    }
                }
            } catch {
                AppLogger.shared.error(category: "backend-diagnostics", "Backend diagnostics query failed: \(error.localizedDescription)")
                DispatchQueue.main.async {
                    isQueryingBackendDiagnostics = false
                    if poller.snapshot.providerID == providerID {
                        backendDiagnosticsResult = nil
                        backendDiagnosticsMessage = error.localizedDescription
                    }
                }
            }
        }
    }
}

private struct VLC2SSWorkspaceStage<Content: View>: View {
    @Environment(\.orbisonicPalette) private var palette

    @ViewBuilder var content: Content

    var body: some View {
        content
            .padding(12)
            .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
            .background(palette.panel.opacity(0.62))
            .overlay(
                RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous)
                    .stroke(palette.stroke, lineWidth: 1)
            )
            .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous))
    }
}

private struct VLC2SSBrandBlock: View {
    @Environment(\.orbisonicPalette) private var palette

    var body: some View {
        HStack(spacing: 9) {
            VLC2SSRibbonMark()
                .frame(width: 23, height: 23)
            Text("VLC2SS")
                .font(.system(size: 13, weight: .semibold, design: .monospaced))
                .foregroundStyle(palette.text)
        }
        .padding(.horizontal, 10)
        .frame(height: 36)
        .background(palette.panel.opacity(0.74))
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius, style: .continuous))
    }
}

private struct VLC2SSRibbonMark: View {
    @Environment(\.orbisonicPalette) private var palette

    private var image: NSImage? {
        Bundle.main.url(forResource: "VLC2SSRibbonMark", withExtension: "png")
            .flatMap(NSImage.init(contentsOf:))
    }

    var body: some View {
        Group {
            if let image {
                Image(nsImage: image)
                    .resizable()
                    .scaledToFit()
            } else {
                Circle()
                    .fill(palette.info.opacity(0.72))
                    .overlay(
                        Circle()
                            .stroke(palette.stroke, lineWidth: 1)
                    )
            }
        }
        .accessibilityHidden(true)
    }
}

private struct SignalPathPanel: View {
    @Environment(\.orbisonicPalette) private var palette

    let snapshot: TelemetrySnapshot
    let activeProfile: ActiveProfile
    let signalPathDisplay: SignalPathDisplay

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            SignalPathSection(title: "VLC Status") {
                SignalPathRow(label: "VLC", value: vlcStatus, color: vlcStatusColor)
                SignalPathRow(label: "Transport", value: snapshot.isActiveTransport ? "active" : VLC2SSDisplayText.placeholder, color: snapshot.isActiveTransport ? palette.live : palette.unavailable)
            }

            SignalPathSection(title: "Signal Path") {
                SignalPathRow(label: "Input Layout", value: snapshot.inputLayoutName)
                SignalPathRow(label: "Renderer", value: rendererDisplayName)
                SignalPathRow(label: "Output 1 Monitor Device", value: signalPathDisplay.monitorOutputDevice)
                SignalPathRow(label: "Output to Sonic Sphere", value: signalPathDisplay.sonicSphereOutputDevice)
            }

            Spacer(minLength: 0)
        }
        .padding(12)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(palette.panel)
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.panelRadius))
    }

    private var vlcStatus: String {
        switch snapshot.status {
        case .active:
            return "live"
        case .stale:
            return "stale"
        case .invalid, .noProvider:
            return VLC2SSDisplayText.placeholder
        }
    }

    private var vlcStatusColor: Color {
        switch snapshot.status {
        case .active:
            return palette.live
        case .stale:
            return palette.warning
        case .invalid, .noProvider:
            return palette.unavailable
        }
    }

    private var rendererDisplayName: String {
        if !snapshot.rendererID.isEmpty {
            return VLC2SSDisplayText.value(snapshot.rendererID)
        }
        return VLC2SSDisplayText.value(activeProfile.rendererID)
    }

}

private struct SignalPathSection<Content: View>: View {
    @Environment(\.orbisonicPalette) private var palette

    let title: String
    @ViewBuilder var content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title)
                .font(.system(size: 13, weight: .semibold))
                .foregroundStyle(palette.text)
            content
        }
    }
}

private struct SignalPathRow: View {
    @Environment(\.orbisonicPalette) private var palette

    let label: String
    let value: String
    var color: Color?

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(label)
                .font(.system(size: 10, weight: .bold))
                .foregroundStyle(palette.secondaryText)
                .lineLimit(1)
            Text(VLC2SSDisplayText.value(value))
                .font(.system(size: 13, weight: .semibold, design: .monospaced))
                .foregroundStyle(color ?? palette.text)
                .lineLimit(1)
                .minimumScaleFactor(0.7)
                .truncationMode(.middle)
        }
        .frame(maxWidth: .infinity, minHeight: 46, alignment: .leading)
        .padding(.vertical, 8)
        .padding(.horizontal, 10)
        .background(palette.panelAlt)
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                .stroke(palette.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
    }
}
