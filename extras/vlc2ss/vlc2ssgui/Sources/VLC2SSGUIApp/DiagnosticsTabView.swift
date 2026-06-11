import Foundation
import SwiftUI
import VLC2SSGUICore

struct DiagnosticsTabView: View {
    let snapshot: TelemetrySnapshot
    let inventory: RendererInventoryResult
    let activeProfile: ActiveProfile
    let activeProfilePath: String
    let runtimeInfo: VLC2SSRuntimeInfo
    let providerID: String
    let routeTestResult: RendererRouteTestResult?
    let routeTestMessage: String
    let isRunningRouteTest: Bool
    let refreshInventory: () -> Void
    let runRouteTest: (RendererRouteTestTarget) -> Void

    @State private var transportExpanded = false
    @State private var routeExpanded = false
    @State private var routeTestExpanded = false
    @State private var installedRenderersExpanded = false
    @State private var diagnosticsExpanded = false
    @State private var logsExpanded = false
    @State private var routeTestOutput = 1
    @State private var selectedRendererID: String?
    @State private var recentLogLines: [String] = []
    @State private var logStatus = "No warnings or errors loaded."
    @State private var isLoadingLogs = false
    @State private var preparedDiagnosticsText = ""

    private var sourceSummary: String {
        snapshot.inputLayoutName.isEmpty ? "unavailable" : snapshot.inputLayoutName
    }

    private var audioSummary: String {
        let sampleRate = snapshot.sampleRate == 0 ? "unavailable Hz" : "\(snapshot.sampleRate) Hz"
        return "\(snapshot.inputChannelCount) in -> \(snapshot.outputChannelCount) out @ \(sampleRate)"
    }

    private var overviewModel: DiagnosticsOverviewModel {
        DiagnosticsOverviewModel(
            snapshot: snapshot,
            appName: runtimeInfo.buildInfo.appName,
            machineAddress: runtimeInfo.machineAddress,
            guiPID: runtimeInfo.guiPID,
            buildDisplay: runtimeInfo.buildInfo.buildDisplay,
            shortBuildHashDisplay: runtimeInfo.buildInfo.shortBuildHashDisplay
        )
    }

    private var vlcLayoutModel: VLCLayoutDiagnosticsModel {
        VLCLayoutDiagnosticsModel(snapshot: snapshot)
    }

    private var diagnosticsContext: DiagnosticsBundleContext {
        DiagnosticsBundleContext(
            snapshot: snapshot,
            inventory: inventory,
            activeProfile: activeProfile,
            activeProfilePath: activeProfilePath,
            appName: runtimeInfo.buildInfo.appName,
            appVersion: runtimeInfo.buildInfo.version,
            appBuild: runtimeInfo.buildInfo.buildNumber,
            appBuildHash: runtimeInfo.buildInfo.buildHashDisplay,
            machineAddress: runtimeInfo.machineAddress,
            guiPID: runtimeInfo.guiPID,
            sourceSummary: sourceSummary,
            audioSummary: audioSummary
        )
    }

    private var diagnosticsEditorText: String {
        preparedDiagnosticsText.isEmpty ? DiagnosticsBundleService.notPreparedText : preparedDiagnosticsText
    }

    private var providerDisplayName: String {
        providerID.isEmpty ? "unavailable" : providerID
    }

    private var routeTestSummary: String {
        if isRunningRouteTest {
            return "testing"
        }
        if let routeTestResult {
            return routeTestResult.displayState
        }
        return routeTestMessage.isEmpty ? "not checked" : routeTestMessage
    }

    private var routeTestPhysicalProof: String {
        routeTestResult?.physicalProof == true ? "passed" : "not run"
    }

    private var routeTestLastMessage: String {
        guard let message = routeTestResult?.message, !message.isEmpty else {
            return routeTestMessage.isEmpty ? "not checked" : routeTestMessage
        }
        return message.replacingOccurrences(of: "_", with: " ")
    }

    private var monitorBackendSummary: String {
        if !snapshot.monitorBackendDiagnosticsAvailable {
            return "unavailable"
        }
        if !snapshot.monitorBackendState.isEmpty {
            return snapshot.monitorBackendState
        }
        if snapshot.monitorBackendStreamOpen {
            return "active"
        }
        return snapshot.monitorBackendPhysicalOutputEnabled ? "not open" : "preview-only"
    }

    private var monitorBackendColor: Color {
        if snapshot.monitorBackendStreamOpen {
            return VLC2SSDesign.live
        }
        if snapshot.monitorBackendState == "failed" {
            return VLC2SSDesign.danger
        }
        if snapshot.monitorBackendPhysicalOutputEnabled {
            return VLC2SSDesign.warning
        }
        return VLC2SSDesign.secondaryText
    }

    private var selectedRenderer: RendererEntry? {
        guard let selectedRendererID else {
            return inventory.entries.first
        }
        return inventory.entries.first { $0.id == selectedRendererID }
    }

    var body: some View {
        ScrollView(.vertical) {
            VStack(spacing: 16) {
                atAGlancePanel
                    .frame(maxWidth: .infinity)
                vlcLayoutPanel
                    .frame(maxWidth: .infinity)
                transportTray
                    .frame(maxWidth: .infinity)
                routeTray
                    .frame(maxWidth: .infinity)
                routeTestTray
                    .frame(maxWidth: .infinity)
                installedRenderersTray
                    .frame(maxWidth: .infinity)
                diagnosticsBundleTray
                    .frame(maxWidth: .infinity)
                logsTray
                    .frame(maxWidth: .infinity)
            }
            .frame(maxWidth: .infinity, alignment: .top)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .top)
        .scrollContentBackground(.hidden)
        .onAppear {
            refreshLogs(expandWhenNotEmpty: false)
        }
    }

    private var atAGlancePanel: some View {
        DiagnosticsOverviewPanel(model: overviewModel)
            .equatable()
    }

    private var vlcLayoutPanel: some View {
        VLCLayoutDiagnosticsPanel(model: vlcLayoutModel)
            .equatable()
    }

    private var transportTray: some View {
        DisclosureTray(
            isExpanded: $transportExpanded,
            title: "Transport And Health",
            style: .diagnostics
        ) {
            VStack(spacing: 8) {
                DiagnosticRow(label: "Transport", value: snapshot.isActiveTransport ? "active" : "not moving", color: snapshot.isActiveTransport ? VLC2SSDesign.live : VLC2SSDesign.unavailable)
                DiagnosticRow(label: "Status", value: snapshot.status.rawValue, color: snapshot.status.uiColor)
                DiagnosticRow(label: "VLC Writer PID", value: snapshot.writerPID == 0 ? "unavailable" : "\(snapshot.writerPID)")
                DiagnosticRow(label: "Schema", value: "\(snapshot.schemaVersion)")
                DiagnosticRow(label: "Sequence", value: "\(snapshot.sequence)")
                DiagnosticRow(label: "Frames", value: "\(snapshot.renderedFrames)")
                DiagnosticRow(label: "Timing Reports", value: "\(snapshot.timingReportCount)")
                DiagnosticRow(label: "Underruns", value: "\(snapshot.underrunCount)", color: snapshot.underrunCount == 0 ? VLC2SSDesign.text : VLC2SSDesign.warning)
                DiagnosticRow(label: "Overruns", value: "\(snapshot.overrunCount)", color: snapshot.overrunCount == 0 ? VLC2SSDesign.text : VLC2SSDesign.warning)
                DiagnosticRow(label: "File Ring", value: "\(snapshot.fileRingOverrunCount)", color: snapshot.fileRingOverrunCount == 0 ? VLC2SSDesign.text : VLC2SSDesign.warning)
                DiagnosticRow(label: "Level Drops", value: "\(snapshot.levelStatsDropCount)", color: snapshot.levelStatsDropCount == 0 ? VLC2SSDesign.text : VLC2SSDesign.warning)
            }
        }
    }

    private var routeTray: some View {
        DisclosureTray(
            isExpanded: $routeExpanded,
            title: "Route Facts",
            style: .diagnostics
        ) {
            VStack(spacing: 8) {
                DiagnosticRow(label: "Input Layout", value: snapshot.inputLayoutName)
                DiagnosticRow(label: "Renderer", value: snapshot.rendererID.isEmpty ? activeProfile.rendererID : snapshot.rendererID)
                DiagnosticRow(
                    label: "Production State",
                    value: snapshot.productionRouteState.isEmpty ? "unavailable" : snapshot.productionRouteState,
                    color: routeColor(snapshot.productionRouteState)
                )
                DiagnosticRow(label: "Production Device", value: snapshot.productionDeviceName)
                DiagnosticRow(label: "Production Range", value: channelRange(start: snapshot.productionChannelStart, count: snapshot.productionChannelCount))
                DiagnosticRow(
                    label: "Monitor State",
                    value: snapshot.monitorRouteState.isEmpty ? "preview-only" : snapshot.monitorRouteState,
                    color: routeColor(snapshot.monitorRouteState.isEmpty ? "preview-only" : snapshot.monitorRouteState)
                )
                DiagnosticRow(label: "Monitor Device", value: snapshot.monitorDeviceName)
                DiagnosticRow(label: "Monitor Range", value: channelRange(start: snapshot.monitorChannelStart, count: snapshot.monitorChannelCount))
                DiagnosticRow(label: "Monitor Downmix", value: snapshot.monitorDownmixPolicy.isEmpty ? ActiveProfile.monitorDownmixPolicyID : snapshot.monitorDownmixPolicy)
                DiagnosticRow(
                    label: "Monitor Backend",
                    value: monitorBackendSummary,
                    color: monitorBackendColor
                )
                DiagnosticRow(
                    label: "Monitor Stream",
                    value: snapshot.monitorBackendStreamOpen ? "open" : "closed",
                    color: snapshot.monitorBackendStreamOpen ? VLC2SSDesign.live : VLC2SSDesign.unavailable
                )
                DiagnosticRow(
                    label: "Monitor Handoff",
                    value: "\(snapshot.monitorBackendHandoffAvailableFrames)/\(snapshot.monitorBackendHandoffCapacityFrames)",
                    color: snapshot.monitorBackendHandoffOverrunFrames == 0 ? VLC2SSDesign.text : VLC2SSDesign.warning
                )
                DiagnosticRow(
                    label: "Monitor Callback",
                    value: "callbacks \(snapshot.monitorBackendCallbackCount), accepted \(snapshot.monitorBackendAcceptedFrames), rejected \(snapshot.monitorBackendRejectedFrames)"
                )
            }
        }
    }

    private var routeTestTray: some View {
        DisclosureTray(
            isExpanded: $routeTestExpanded,
            title: "Route Test",
            style: .diagnostics
        ) {
            VStack(spacing: 10) {
                DiagnosticRow(label: "Provider ID", value: providerDisplayName)
                DiagnosticRow(label: "Result", value: routeTestSummary)
                DiagnosticRow(label: "Physical", value: routeTestPhysicalProof)
                DiagnosticRow(
                    label: "Channels",
                    value: routeTestResult?.channelRangeDescription ?? "not checked"
                )
                DiagnosticRow(label: "Last", value: routeTestLastMessage)

                Stepper(value: $routeTestOutput, in: 1...31) {
                    SettingRow(
                        label: "Output",
                        value: routeTestOutput == 31 ? "31 Sub/LFE" : "\(routeTestOutput)"
                    )
                }
                .disabled(providerID.isEmpty || isRunningRouteTest)

                RouteTestButtonGrid(
                    providerID: providerID,
                    isRunningRouteTest: isRunningRouteTest,
                    routeTestOutput: routeTestOutput,
                    runRouteTest: runRouteTest
                )
            }
        }
    }

    private var installedRenderersTray: some View {
        DisclosureTray(
            isExpanded: $installedRenderersExpanded,
            title: "Installed Renderers",
            style: .diagnostics
        ) {
            VStack(spacing: 10) {
                HStack(spacing: 8) {
                    Button("Refresh") {
                        AppLogger.shared.info(category: "renderer-inventory", "Manual renderer inventory refresh requested.")
                        refreshInventory()
                    }
                    .buttonStyle(.bordered)
                    Spacer()
                    Text(inventory.rendererRoot)
                        .font(.system(size: 11, weight: .medium, design: .monospaced))
                        .foregroundStyle(VLC2SSDesign.secondaryText)
                        .lineLimit(1)
                        .truncationMode(.middle)
                }
                if let error = inventory.error {
                    Text(error)
                        .font(.system(size: 12, weight: .semibold))
                        .foregroundStyle(VLC2SSDesign.warning)
                        .frame(maxWidth: .infinity, alignment: .leading)
                }
                RendererTableView(entries: inventory.entries, selectedRendererID: $selectedRendererID)
                Divider()
                    .overlay(VLC2SSDesign.stroke)
                OutputRouteSettingsSection(title: "Selected Renderer") {
                    selectedRendererDetail
                }
            }
        }
    }

    @ViewBuilder
    private var selectedRendererDetail: some View {
        if let renderer = selectedRenderer {
            SettingRow(label: "ID", value: renderer.id)
            SettingRow(label: "Name", value: renderer.displayName)
            SettingRow(label: "Family", value: renderer.family)
            SettingRow(label: "Channels", value: renderer.channelCount.map(String.init) ?? "unavailable")
            SettingRow(label: "Outputs", value: renderer.outputCount.map(String.init) ?? "unavailable")
            SettingRow(label: "LFE Index", value: renderer.lfeOutputIndex.map(String.init) ?? "unavailable")
            SettingRow(label: "Target", value: renderer.targetTopology ?? "unavailable")
            SettingRow(label: "Validation", value: renderer.validationState.displayName)
            Button("Copy Path") {
                Pasteboard.copy(renderer.path ?? "built-in:equal_mono_31")
            }
            .buttonStyle(.bordered)
            .disabled(renderer.path == nil)
            .frame(maxWidth: .infinity, alignment: .leading)
        } else {
            Text("No renderer selected")
                .font(.system(size: 12, weight: .medium))
                .foregroundStyle(VLC2SSDesign.secondaryText)
                .frame(maxWidth: .infinity, alignment: .leading)
        }
    }

    private var diagnosticsBundleTray: some View {
        DisclosureTray(
            isExpanded: $diagnosticsExpanded,
            title: "Diagnostics Bundle",
            style: .diagnostics
        ) {
            VStack(spacing: 10) {
                HStack {
                    Button("Copy Diagnostics") {
                        let text = DiagnosticsBundleService.makeBundle(context: diagnosticsContext)
                        preparedDiagnosticsText = text
                        Pasteboard.copy(text)
                        AppLogger.shared.notice(category: "diagnostics", "Copied diagnostics bundle to pasteboard.")
                        refreshLogs(expandWhenNotEmpty: false)
                    }
                    .buttonStyle(.borderedProminent)
                    Spacer()
                    Text("registry: \(AppPaths.telemetryRegistryPath)")
                        .font(.system(size: 11, weight: .medium, design: .monospaced))
                        .foregroundStyle(VLC2SSDesign.secondaryText)
                        .lineLimit(1)
                        .truncationMode(.middle)
                }
                TextEditor(text: .constant(diagnosticsEditorText))
                    .font(.system(size: 11, weight: .regular, design: .monospaced))
                    .foregroundStyle(VLC2SSDesign.text)
                    .scrollContentBackground(.hidden)
                    .background(Color.black.opacity(0.2))
                    .overlay(
                        RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                            .stroke(VLC2SSDesign.stroke, lineWidth: 1)
                    )
                    .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
                    .frame(height: 180)
            }
        }
    }

    private var logsTray: some View {
        DisclosureTray(
            isExpanded: $logsExpanded,
            title: "Logs",
            style: .diagnostics
        ) {
            VStack(alignment: .leading, spacing: 10) {
                DiagnosticRow(label: "Log File", value: AppLogger.logFilePath)
                HStack(spacing: 10) {
                    Button {
                        refreshLogs(expandWhenNotEmpty: false)
                    } label: {
                        Label("Refresh Logs", systemImage: "arrow.clockwise")
                            .frame(maxWidth: .infinity)
                    }
                    .buttonStyle(.bordered)
                    .disabled(isLoadingLogs)
                }

                if recentLogLines.isEmpty {
                    Text(logStatus)
                        .font(.system(size: 12, weight: .medium))
                        .foregroundStyle(VLC2SSDesign.secondaryText)
                        .frame(maxWidth: .infinity, alignment: .leading)
                } else {
                    VStack(alignment: .leading, spacing: 6) {
                        ForEach(Array(recentLogLines.enumerated()), id: \.offset) { _, line in
                            Text(line)
                                .font(.system(size: 11, weight: .medium, design: .monospaced))
                                .foregroundStyle(VLC2SSDesign.text)
                                .textSelection(.enabled)
                                .lineLimit(3)
                                .truncationMode(.middle)
                                .frame(maxWidth: .infinity, alignment: .leading)
                                .padding(8)
                                .background(
                                    RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                                        .fill(Color.black.opacity(0.18))
                                )
                        }
                    }
                }
            }
        }
    }

    private func refreshLogs(expandWhenNotEmpty: Bool) {
        isLoadingLogs = true
        DispatchQueue.global(qos: .utility).async {
            let lines = AppLogger.recentWarningAndErrorLines()
            DispatchQueue.main.async {
                recentLogLines = lines
                logStatus = lines.isEmpty ? "No recent warning or error log lines." : "Loaded recent warning and error log lines."
                isLoadingLogs = false
                if expandWhenNotEmpty, !lines.isEmpty {
                    logsExpanded = true
                }
            }
        }
    }

    private func channelRange(start: UInt32, count: UInt32) -> String {
        guard count > 0 else {
            return "none"
        }
        let first = start + 1
        let last = start + count
        return first == last ? "ch \(first)" : "ch \(first)-\(last)"
    }

    private func routeColor(_ state: String) -> Color {
        switch state.lowercased() {
        case "active":
            return VLC2SSDesign.live
        case "preview-only", "muted", "starting":
            return VLC2SSDesign.warning
        case "disabled":
            return VLC2SSDesign.text
        case "failed":
            return VLC2SSDesign.danger
        default:
            return VLC2SSDesign.text
        }
    }
}

private struct DiagnosticsOverviewPanel: View, Equatable {
    let model: DiagnosticsOverviewModel

    var body: some View {
        WorkbenchPanel(title: "At A Glance") {
            DiagnosticsFactGrid(model: model)
        }
    }
}

private struct DiagnosticsFactGrid: View, Equatable {
    let model: DiagnosticsOverviewModel

    var body: some View {
        VStack(spacing: 8) {
            ForEach(rowIndices, id: \.self) { index in
                HStack(spacing: 8) {
                    diagnosticRow(for: model.facts[index])
                    if index + 1 < model.facts.count {
                        diagnosticRow(for: model.facts[index + 1])
                    } else {
                        Color.clear
                            .frame(maxWidth: .infinity, minHeight: 36)
                    }
                }
            }
        }
    }

    private var rowIndices: [Int] {
        Array(stride(from: 0, to: model.facts.count, by: 2))
    }

    private func diagnosticRow(for fact: DiagnosticsFact) -> some View {
        DiagnosticRow(
            label: fact.label,
            value: fact.value,
            color: fact.label == "Last Error" && model.lastErrorIsWarning ? VLC2SSDesign.warning : VLC2SSDesign.text
        )
    }
}

private struct VLCLayoutDiagnosticsPanel: View, Equatable {
    let model: VLCLayoutDiagnosticsModel

    var body: some View {
        WorkbenchPanel(title: "VLC Layout") {
            VLCLayoutFixedGrid(items: model.items)
        }
    }
}

private struct VLCLayoutFixedGrid: View, Equatable {
    private static let columnCount = 6

    let items: [VLCLayoutDiagnosticsItem]

    var body: some View {
        VStack(spacing: 8) {
            ForEach(rowStarts, id: \.self) { start in
                HStack(spacing: 8) {
                    ForEach(0..<Self.columnCount, id: \.self) { offset in
                        let index = start + offset
                        if index < items.count {
                            VLCLayoutPill(
                                name: items[index].name,
                                isActive: items[index].isActive
                            )
                        } else {
                            Color.clear
                                .frame(maxWidth: .infinity, minHeight: 28)
                        }
                    }
                }
            }
        }
    }

    private var rowStarts: [Int] {
        Array(stride(from: 0, to: items.count, by: Self.columnCount))
    }
}

private struct DiagnosticRow: View {
    let label: String
    let value: String
    var color: Color = VLC2SSDesign.text

    var body: some View {
        HStack(spacing: 12) {
            Text(label)
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(VLC2SSDesign.secondaryText)
                .frame(width: 132, alignment: .leading)
            Text(value.isEmpty ? "unavailable" : value)
                .font(.system(size: 12, weight: .medium, design: .monospaced))
                .foregroundStyle(color)
                .lineLimit(1)
                .truncationMode(.middle)
                .frame(minWidth: 0, maxWidth: .infinity, alignment: .leading)
                .layoutPriority(-1)
        }
        .frame(height: 36)
        .padding(.vertical, 6)
        .padding(.horizontal, 8)
        .background(VLC2SSDesign.panelAlt)
        .overlay(
            RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                .stroke(VLC2SSDesign.stroke, lineWidth: 1)
        )
        .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
    }
}

private struct RouteTestButtonGrid: View {
    let providerID: String
    let isRunningRouteTest: Bool
    let routeTestOutput: Int
    let runRouteTest: (RendererRouteTestTarget) -> Void

    var body: some View {
        VStack(spacing: 10) {
            HStack(spacing: 10) {
                button("Test Output", style: .primary) {
                    .productionOutput(routeTestOutput)
                }
                button("All Spatial") {
                    .productionAllSpatialLow
                }
            }
            HStack(spacing: 10) {
                button("Sub/LFE") {
                    .productionSubLFE
                }
                button("Monitor L/R") {
                    .monitorLR
                }
            }
        }
    }

    private enum ButtonEmphasis {
        case primary
        case secondary
    }

    @ViewBuilder
    private func button(
        _ title: String,
        style: ButtonEmphasis = .secondary,
        target: @escaping () -> RendererRouteTestTarget
    ) -> some View {
        if style == .primary {
            Button(title) {
                runRouteTest(target())
            }
            .buttonStyle(.borderedProminent)
            .frame(maxWidth: .infinity)
            .disabled(providerID.isEmpty || isRunningRouteTest)
        } else {
            Button(title) {
                runRouteTest(target())
            }
            .buttonStyle(.bordered)
            .frame(maxWidth: .infinity)
            .disabled(providerID.isEmpty || isRunningRouteTest)
        }
    }
}

private struct VLCLayoutPill: View {
    let name: String
    let isActive: Bool

    var body: some View {
        Text(name)
            .font(.system(size: 11, weight: isActive ? .bold : .semibold, design: .monospaced))
            .foregroundStyle(isActive ? VLC2SSDesign.live : VLC2SSDesign.secondaryText)
            .lineLimit(1)
            .minimumScaleFactor(0.85)
            .frame(maxWidth: .infinity, minHeight: 28)
            .padding(.horizontal, 8)
            .background(
                RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                    .fill(isActive ? VLC2SSDesign.live.opacity(0.18) : VLC2SSDesign.panelAlt)
            )
            .overlay(
                RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius)
                    .stroke(isActive ? VLC2SSDesign.live.opacity(0.75) : VLC2SSDesign.stroke, lineWidth: 1)
            )
            .clipShape(RoundedRectangle(cornerRadius: VLC2SSDesign.controlRadius))
            .accessibilityLabel("VLC layout \(name)")
            .accessibilityValue(isActive ? "Active" : "Inactive")
    }
}
