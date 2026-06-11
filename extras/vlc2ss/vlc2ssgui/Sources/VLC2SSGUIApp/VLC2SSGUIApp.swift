import AppKit
import SwiftUI
import VLC2SSGUICore

private enum VLC2SSWindowMetrics {
    static let minimumSize = NSSize(width: 1360, height: 820)
}

@main
struct VLC2SSGUIApp: App {
    @NSApplicationDelegateAdaptor(VLC2SSGUIAppDelegate.self) private var appDelegate

    init() {
        AppLogger.shared.notice(category: "app", "VLC2SSGUI launched.")
    }

    var body: some Scene {
        WindowGroup {
            RootView()
                .frame(
                    minWidth: VLC2SSWindowMetrics.minimumSize.width,
                    minHeight: VLC2SSWindowMetrics.minimumSize.height
                )
        }
        .defaultSize(
            width: VLC2SSWindowMetrics.minimumSize.width,
            height: VLC2SSWindowMetrics.minimumSize.height
        )
    }
}

private final class VLC2SSGUIAppDelegate: NSObject, NSApplicationDelegate {
    func applicationWillFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.regular)
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        DispatchQueue.main.async {
            self.configureMainWindows()
            NSApp.activate(ignoringOtherApps: true)
            NSApp.windows.first?.makeKeyAndOrderFront(nil)
        }
    }

    private func configureMainWindows() {
        for window in NSApp.windows {
            window.minSize = VLC2SSWindowMetrics.minimumSize
        }
    }
}
