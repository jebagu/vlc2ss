import Combine
import Foundation

public struct TelemetryPollCadence: Equatable {
    public let active: TimeInterval
    public let stale: TimeInterval
    public let noProvider: TimeInterval

    public init(active: TimeInterval = 1.0 / 30.0, stale: TimeInterval = 0.5, noProvider: TimeInterval = 1.0) {
        self.active = active
        self.stale = stale
        self.noProvider = noProvider
    }

    public static let standard = TelemetryPollCadence()

    public func interval(for status: ProviderState) -> TimeInterval {
        switch status {
        case .active:
            return active
        case .stale:
            return stale
        case .invalid, .noProvider:
            return noProvider
        }
    }
}

public final class TelemetryPoller: ObservableObject {
    @Published public private(set) var snapshot: TelemetrySnapshot
    @Published public private(set) var isPolling: Bool

    private var reader: TelemetryReader
    private let staleAfterMS: UInt64
    private let cadence: TelemetryPollCadence
    private var timer: Timer?
    private let queue = DispatchQueue(label: "app.vlc2ss.gui.telemetry-reader", qos: .utility)
    private var readInFlight = false
    private var lastLoggedReadError = ""
    private var lastLoggedProviderID = ""
    private var lastLoggedStatus: ProviderState = .noProvider
    private var providerCache: TelemetryProviderCache

    public init(reader: TelemetryReader = TelemetryReader(), cadence: TelemetryPollCadence = .standard) {
        self.reader = reader
        self.staleAfterMS = reader.staleAfterMS
        self.cadence = cadence
        self.snapshot = TelemetrySnapshot()
        self.isPolling = false
        self.providerCache = TelemetryProviderCache(initialProvider: reader.provider)
    }

    deinit {
        timer?.invalidate()
    }

    public func start() {
        guard !isPolling else {
            return
        }
        AppLogger.shared.notice(category: "telemetry", "Starting telemetry poller.")
        isPolling = true
        readNow()
    }

    public func stop() {
        timer?.invalidate()
        timer = nil
        isPolling = false
        AppLogger.shared.notice(category: "telemetry", "Stopped telemetry poller.")
    }

    public func readNow() {
        guard !readInFlight else {
            return
        }
        timer?.invalidate()
        timer = nil
        readInFlight = true
        let reader = self.reader
        queue.async {
            let frame = reader.readFrame()
            let next = frame.makeSnapshot()
            DispatchQueue.main.async { [weak self] in
                guard let self else {
                    return
                }
                self.readInFlight = false
                if self.providerCache.observe(status: frame.status, providerID: frame.providerID, usedProvider: reader.provider) {
                    self.refreshReader()
                }
                self.logTelemetryTransition(
                    status: frame.status,
                    providerID: frame.providerID,
                    readError: frame.readError
                )
                if TelemetryPollPublishDecision.shouldPublish(current: self.snapshot, next: next) {
                    self.snapshot = next
                }
                self.scheduleNextRead(for: frame.status)
            }
        }
    }

    public func setProvider(_ provider: String?) {
        let normalized = provider?.trimmingCharacters(in: .whitespacesAndNewlines)
        providerCache.setExplicitProvider(normalized?.isEmpty == false ? normalized : nil)
        refreshReader()
        AppLogger.shared.notice(category: "telemetry", "Provider override changed to \(normalized?.isEmpty == false ? normalized! : "auto registry").")
        readNow()
    }

    private func scheduleNextRead(for status: ProviderState) {
        guard isPolling else {
            return
        }
        timer?.invalidate()
        timer = Timer.scheduledTimer(withTimeInterval: cadence.interval(for: status), repeats: false) { [weak self] _ in
            self?.timer = nil
            self?.readNow()
        }
    }

    private func refreshReader() {
        reader = TelemetryReader(
            provider: providerCache.readerProvider,
            staleAfterMS: staleAfterMS,
            fallbackToAutoRegistryOnFailure: providerCache.shouldFallbackToAutoRegistryOnFailure
        )
    }

    private func logTelemetryTransition(status: ProviderState, providerID: String, readError: String) {
        if !readError.isEmpty, readError != lastLoggedReadError {
            AppLogger.shared.error(category: "telemetry", "Read error: \(readError)")
            lastLoggedReadError = readError
        }

        if providerID != lastLoggedProviderID || status != lastLoggedStatus {
            AppLogger.shared.info(
                category: "telemetry",
                "Provider state changed: status=\(status.rawValue) provider=\(providerID.isEmpty ? "unavailable" : providerID)"
            )
            lastLoggedProviderID = providerID
            lastLoggedStatus = status
        }
    }
}

enum TelemetryPollPublishDecision {
    static func shouldPublish(current: TelemetrySnapshot, next: TelemetrySnapshot) -> Bool {
        next.isActiveTransport || MeterPublishDecision.shouldPublish(current: current, next: next)
    }
}

struct TelemetryProviderCache {
    private(set) var explicitProvider: String?
    private(set) var cachedAutoProvider: String?

    init(initialProvider: String? = nil) {
        setExplicitProvider(initialProvider)
    }

    var readerProvider: String? {
        explicitProvider ?? cachedAutoProvider
    }

    var shouldFallbackToAutoRegistryOnFailure: Bool {
        explicitProvider == nil && cachedAutoProvider != nil
    }

    mutating func setExplicitProvider(_ provider: String?) {
        let normalized = provider?.trimmingCharacters(in: .whitespacesAndNewlines)
        explicitProvider = normalized?.isEmpty == false ? normalized : nil
        cachedAutoProvider = nil
    }

    @discardableResult
    mutating func observe(snapshot: TelemetrySnapshot, usedProvider: String?) -> Bool {
        observe(status: snapshot.status, providerID: snapshot.providerID, usedProvider: usedProvider)
    }

    @discardableResult
    mutating func observe(status: ProviderState, providerID: String, usedProvider: String?) -> Bool {
        guard explicitProvider == nil else {
            return false
        }

        if status == .active, !providerID.isEmpty {
            guard cachedAutoProvider != providerID else {
                return false
            }
            cachedAutoProvider = providerID
            return true
        }

        if usedProvider != nil, cachedAutoProvider != nil {
            cachedAutoProvider = nil
            return true
        }

        return false
    }
}
