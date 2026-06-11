#!/usr/bin/env swift

import ApplicationServices
import CoreGraphics
import Foundation

private let appName = "VLC2SSGUI"
private let appBundleID = "app.vlc2ss.gui"
private let diagnosticsTabID = "vlc2ss.tab.diagnostics"
private let defaultTrayIDs = [
    "vlc2ss.tray.transport-and-health",
    "vlc2ss.tray.route-facts",
    "vlc2ss.tray.route-test",
    "vlc2ss.tray.installed-renderers",
    "vlc2ss.tray.diagnostics-bundle",
    "vlc2ss.tray.logs"
]

private struct Arguments {
    var pid: pid_t?
    var dump = false
    var coordinateOnly = false
    var loops = 1
    var trayIDs = defaultTrayIDs
}

private struct WindowTarget {
    let pid: pid_t
    let windowID: CGWindowID
    let bounds: CGRect
}

private struct PressResult {
    let identifier: String
    let beforeValue: String
    let afterValue: String
    let milliseconds: Double
}

private enum AutomationError: Error, CustomStringConvertible {
    case missingValue(String)
    case appWindowNotFound
    case elementNotFound(String)
    case actionFailed(String, AXError)

    var description: String {
        switch self {
        case .missingValue(let value):
            return "missing value: \(value)"
        case .appWindowNotFound:
            return "no onscreen \(appName) window found"
        case .elementNotFound(let identifier):
            return "AX element not found: \(identifier)"
        case .actionFailed(let identifier, let error):
            return "AX press failed for \(identifier): \(error.rawValue)"
        }
    }
}

private func parseArguments() throws -> Arguments {
    var args = Arguments()
    var iterator = CommandLine.arguments.dropFirst().makeIterator()

    while let arg = iterator.next() {
        switch arg {
        case "--dump":
            args.dump = true
        case "--coordinate-only":
            args.coordinateOnly = true
        case "--loops":
            guard let value = iterator.next(), let loops = Int(value), loops > 0 else {
                throw AutomationError.missingValue("--loops")
            }
            args.loops = loops
        case "--pid":
            guard let value = iterator.next(), let pid = pid_t(value) else {
                throw AutomationError.missingValue("--pid")
            }
            args.pid = pid
        case "--trays":
            guard let value = iterator.next() else {
                throw AutomationError.missingValue("--trays")
            }
            args.trayIDs = value
                .split(separator: ",")
                .map { String($0).trimmingCharacters(in: .whitespacesAndNewlines) }
                .filter { !$0.isEmpty }
        case "--help", "-h":
            print("""
            Usage: swift ax-click-diagnostics-trays.swift [--pid PID] [--dump] [--coordinate-only] [--loops N] [--trays id1,id2]

            Finds the onscreen VLC2SSGUI window, presses the Diagnostics tab, then presses
            the Diagnostics tray headers by AXIdentifier and reports milliseconds to the
            expanded/collapsed AXValue change. If the app's AX content tree is unavailable,
            it falls back to CoreGraphics coordinate clicks against the fixed GUI shell.
            """)
            exit(0)
        default:
            throw AutomationError.missingValue("unknown argument \(arg)")
        }
    }

    return args
}

private func stringAttribute(_ element: AXUIElement, _ attribute: String) -> String {
    var value: CFTypeRef?
    guard AXUIElementCopyAttributeValue(element, attribute as CFString, &value) == .success else {
        return ""
    }
    return value as? String ?? ""
}

private func elementArrayAttribute(_ element: AXUIElement, _ attribute: String) -> [AXUIElement] {
    var value: CFTypeRef?
    guard AXUIElementCopyAttributeValue(element, attribute as CFString, &value) == .success else {
        return []
    }
    return value as? [AXUIElement] ?? []
}

private func childElements(of element: AXUIElement) -> [AXUIElement] {
    var children = [AXUIElement]()
    let childAttributes = [
        kAXChildrenAttribute as String,
        "AXVisibleChildren",
        "AXContents",
        "AXRows",
        "AXColumns"
    ]

    for attribute in childAttributes {
        children.append(contentsOf: elementArrayAttribute(element, attribute))
    }

    return children
}

private func findElement(
    in root: AXUIElement,
    maxDepth: Int = 18,
    matching predicate: (AXUIElement) -> Bool
) -> AXUIElement? {
    var visited = Set<CFHashCode>()

    func walk(_ element: AXUIElement, depth: Int) -> AXUIElement? {
        let hash = CFHash(element)
        guard !visited.contains(hash), depth <= maxDepth else {
            return nil
        }
        visited.insert(hash)

        if predicate(element) {
            return element
        }

        for child in childElements(of: element) {
            if let match = walk(child, depth: depth + 1) {
                return match
            }
        }

        return nil
    }

    return walk(root, depth: 0)
}

private func dumpElements(in root: AXUIElement, maxDepth: Int = 10) {
    var visited = Set<CFHashCode>()

    func walk(_ element: AXUIElement, depth: Int) {
        let hash = CFHash(element)
        guard !visited.contains(hash), depth <= maxDepth else {
            return
        }
        visited.insert(hash)

        let role = stringAttribute(element, kAXRoleAttribute as String)
        let identifier = stringAttribute(element, "AXIdentifier")
        let title = stringAttribute(element, kAXTitleAttribute as String)
        let description = stringAttribute(element, kAXDescriptionAttribute as String)
        let value = stringAttribute(element, kAXValueAttribute as String)

        if !identifier.isEmpty || role == kAXButtonRole as String {
            let indent = String(repeating: "  ", count: depth)
            print("\(indent)\(role) id=\(identifier) title=\(title) description=\(description) value=\(value)")
        }

        for child in childElements(of: element) {
            walk(child, depth: depth + 1)
        }
    }

    walk(root, depth: 0)
}

private func onscreenTarget() -> WindowTarget? {
    let windows = (CGWindowListCopyWindowInfo([.optionOnScreenOnly], CGWindowID(0)) as? [[String: Any]]) ?? []
    let candidates = windows.compactMap { window -> (target: WindowTarget, area: CGFloat)? in
        guard (window[kCGWindowOwnerName as String] as? String) == appName,
              let pid = window[kCGWindowOwnerPID as String] as? pid_t,
              let windowNumber = window[kCGWindowNumber as String] as? CGWindowID,
              let bounds = window[kCGWindowBounds as String] as? [String: Any],
              let x = bounds["X"] as? CGFloat,
              let y = bounds["Y"] as? CGFloat,
              let width = bounds["Width"] as? CGFloat,
              let height = bounds["Height"] as? CGFloat else {
            return nil
        }
        let target = WindowTarget(
            pid: pid,
            windowID: windowNumber,
            bounds: CGRect(x: x, y: y, width: width, height: height)
        )
        return (target, width * height)
    }

    return candidates.max { $0.area < $1.area }?.target
}

private func onscreenTarget(pid: pid_t) -> WindowTarget? {
    let windows = (CGWindowListCopyWindowInfo([.optionOnScreenOnly], CGWindowID(0)) as? [[String: Any]]) ?? []
    return windows.compactMap { window -> WindowTarget? in
        guard (window[kCGWindowOwnerPID as String] as? pid_t) == pid,
              let windowNumber = window[kCGWindowNumber as String] as? CGWindowID,
              let bounds = window[kCGWindowBounds as String] as? [String: Any],
              let x = bounds["X"] as? CGFloat,
              let y = bounds["Y"] as? CGFloat,
              let width = bounds["Width"] as? CGFloat,
              let height = bounds["Height"] as? CGFloat else {
            return nil
        }
        return WindowTarget(
            pid: pid,
            windowID: windowNumber,
            bounds: CGRect(x: x, y: y, width: width, height: height)
        )
    }
    .max { ($0.bounds.width * $0.bounds.height) < ($1.bounds.width * $1.bounds.height) }
}

private func windows(for pid: pid_t) -> [AXUIElement] {
    let app = AXUIElementCreateApplication(pid)
    return elementArrayAttribute(app, kAXWindowsAttribute as String)
}

private func waitForWindow(pid: pid_t, timeout: TimeInterval = 3.0) -> AXUIElement? {
    let deadline = Date().addingTimeInterval(timeout)
    repeat {
        if let window = windows(for: pid).first {
            return window
        }
        usleep(50_000)
    } while Date() < deadline
    return nil
}

private func element(withIdentifier identifier: String, in root: AXUIElement) -> AXUIElement? {
    findElement(in: root) { element in
        stringAttribute(element, "AXIdentifier") == identifier
    }
}

private func press(identifier: String, in root: AXUIElement, pid: pid_t) throws -> PressResult {
    guard let targetElement = element(withIdentifier: identifier, in: root) else {
        throw AutomationError.elementNotFound(identifier)
    }

    let before = stringAttribute(targetElement, kAXValueAttribute as String)
    let start = DispatchTime.now().uptimeNanoseconds
    let error = AXUIElementPerformAction(targetElement, kAXPressAction as CFString)
    guard error == .success else {
        throw AutomationError.actionFailed(identifier, error)
    }

    var after = before
    let deadline = Date().addingTimeInterval(0.75)
    repeat {
        if let window = windows(for: pid).first,
           let updated = element(withIdentifier: identifier, in: window) {
            after = stringAttribute(updated, kAXValueAttribute as String)
            if after != before {
                break
            }
        }
        usleep(5_000)
    } while Date() < deadline

    let end = DispatchTime.now().uptimeNanoseconds
    let milliseconds = Double(end - start) / 1_000_000.0
    return PressResult(identifier: identifier, beforeValue: before, afterValue: after, milliseconds: milliseconds)
}

private func click(point: CGPoint) -> Double {
    let source = CGEventSource(stateID: .hidSystemState)
    let start = DispatchTime.now().uptimeNanoseconds
    CGEvent(mouseEventSource: source, mouseType: .mouseMoved, mouseCursorPosition: point, mouseButton: .left)?
        .post(tap: .cghidEventTap)
    CGEvent(mouseEventSource: source, mouseType: .leftMouseDown, mouseCursorPosition: point, mouseButton: .left)?
        .post(tap: .cghidEventTap)
    usleep(20_000)
    CGEvent(mouseEventSource: source, mouseType: .leftMouseUp, mouseCursorPosition: point, mouseButton: .left)?
        .post(tap: .cghidEventTap)
    let end = DispatchTime.now().uptimeNanoseconds
    return Double(end - start) / 1_000_000.0
}

private func diagnosticsTabPoint(in bounds: CGRect) -> CGPoint {
    CGPoint(x: bounds.maxX - 79, y: bounds.minY + 34)
}

private func coordinateTrayPoints(in bounds: CGRect, trayIDs: [String]) -> [(String, CGPoint)] {
    let firstTrayCenterY = bounds.minY + 460
    let trayStride: CGFloat = 78
    let trayX = bounds.minX + 392
    return trayIDs.enumerated().map { index, identifier in
        (identifier, CGPoint(x: trayX, y: firstTrayCenterY + trayStride * CGFloat(index)))
    }
}

private func runCoordinateFallback(target: WindowTarget, trayIDs: [String], loops: Int) {
    print(String(
        format: "coordinate_fallback pid=%d window=%u bounds={x:%.0f,y:%.0f,w:%.0f,h:%.0f}",
        target.pid,
        target.windowID,
        target.bounds.origin.x,
        target.bounds.origin.y,
        target.bounds.width,
        target.bounds.height
    ))

    let tabMS = click(point: diagnosticsTabPoint(in: target.bounds))
    print(String(format: "POSTED %.1fms %@", tabMS, diagnosticsTabID))
    usleep(220_000)

    let trayPoints = coordinateTrayPoints(in: target.bounds, trayIDs: trayIDs)
    for loop in 1...loops {
        for (identifier, point) in trayPoints {
            let openMS = click(point: point)
            usleep(180_000)
            let closeMS = click(point: point)
            usleep(80_000)
            print(String(
                format: "POSTED loop=%d expand=%.1fms collapse=%.1fms %@ at={x:%.0f,y:%.0f}",
                loop,
                openMS,
                closeMS,
                identifier,
                point.x,
                point.y
            ))
        }
    }
}

do {
    let args = try parseArguments()
    guard let target = args.pid.flatMap(onscreenTarget(pid:)) ?? onscreenTarget() else {
        throw AutomationError.appWindowNotFound
    }
    let pid = target.pid
    guard let window = waitForWindow(pid: pid) else {
        throw AutomationError.appWindowNotFound
    }

    print("target_pid=\(pid) bundle_id=\(appBundleID)")

    if args.dump {
        dumpElements(in: window)
        exit(0)
    }

    if args.coordinateOnly || element(withIdentifier: diagnosticsTabID, in: window) == nil {
        runCoordinateFallback(target: target, trayIDs: args.trayIDs, loops: args.loops)
        exit(0)
    }

    _ = try press(identifier: diagnosticsTabID, in: window, pid: pid)
    usleep(120_000)

    var results = [PressResult]()
    for _ in 1...args.loops {
        for identifier in args.trayIDs {
            guard let currentWindow = windows(for: pid).first else {
                throw AutomationError.appWindowNotFound
            }
            let expanded = try press(identifier: identifier, in: currentWindow, pid: pid)
            results.append(expanded)
            usleep(80_000)

            guard let updatedWindow = windows(for: pid).first else {
                throw AutomationError.appWindowNotFound
            }
            let collapsed = try press(identifier: identifier, in: updatedWindow, pid: pid)
            results.append(collapsed)
            usleep(80_000)
        }
    }

    for result in results {
        let status = result.milliseconds <= 100.0 ? "PASS" : "SLOW"
        print(String(
            format: "%@ %.1fms %@ %@ -> %@",
            status,
            result.milliseconds,
            result.identifier,
            result.beforeValue,
            result.afterValue
        ))
    }
} catch {
    fputs("ERROR: \(error)\n", stderr)
    exit(1)
}
