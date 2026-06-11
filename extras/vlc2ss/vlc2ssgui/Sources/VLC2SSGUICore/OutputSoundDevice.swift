import CoreAudio
import Foundation

public struct OutputSoundDevice: Equatable, Identifiable {
    public static let systemDefaultID = "system-default"
    public static let notSetID = "not-set"

    public let id: String
    public let name: String
    public let isSystemDefault: Bool

    public init(id: String, name: String, isSystemDefault: Bool = false) {
        self.id = id
        self.name = name
        self.isSystemDefault = isSystemDefault
    }

    public static let systemDefault = OutputSoundDevice(
        id: systemDefaultID,
        name: "System Default",
        isSystemDefault: true
    )

    public static let notSet = OutputSoundDevice(
        id: notSetID,
        name: "not set"
    )
}

public enum OutputSoundDeviceResolver {
    public static func displayName(
        selectedDeviceID: String,
        nameSnapshot: String = "",
        devices: [OutputSoundDevice]
    ) -> String {
        if selectedDeviceID.isEmpty || selectedDeviceID == OutputSoundDevice.systemDefaultID {
            return OutputSoundDevice.systemDefault.name
        }
        if selectedDeviceID == OutputSoundDevice.notSetID {
            return OutputSoundDevice.notSet.name
        }
        if let device = devices.first(where: { $0.id == selectedDeviceID }) {
            return device.name
        }
        let trimmedSnapshot = nameSnapshot.trimmingCharacters(in: .whitespacesAndNewlines)
        return trimmedSnapshot.isEmpty ? "Unavailable Device" : "\(trimmedSnapshot) (unavailable)"
    }
}

public enum OutputSoundDeviceInventory {
    public static func load() -> [OutputSoundDevice] {
        var devices = [OutputSoundDevice.systemDefault]
        devices.append(contentsOf: coreAudioOutputDevices())
        return devices
    }

    public static func defaultSonicSphereDevice(in devices: [OutputSoundDevice]) -> OutputSoundDevice? {
        devices.first { device in
            !device.isSystemDefault &&
                device.id != OutputSoundDevice.notSetID &&
                device.name.range(
                    of: "Dante Virtual Soundcard",
                    options: [.caseInsensitive, .diacriticInsensitive]
                ) != nil
        }
    }

    private static func coreAudioOutputDevices() -> [OutputSoundDevice] {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDevices,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var dataSize: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(
            AudioObjectID(kAudioObjectSystemObject),
            &address,
            0,
            nil,
            &dataSize
        ) == noErr else {
            return []
        }

        let count = Int(dataSize) / MemoryLayout<AudioObjectID>.size
        guard count > 0 else {
            return []
        }

        var ids = [AudioObjectID](repeating: 0, count: count)
        guard AudioObjectGetPropertyData(
            AudioObjectID(kAudioObjectSystemObject),
            &address,
            0,
            nil,
            &dataSize,
            &ids
        ) == noErr else {
            return []
        }

        var seen = Set<String>()
        return ids.compactMap { audioObjectID in
            guard hasOutputStreams(audioObjectID),
                  let uid = stringProperty(kAudioDevicePropertyDeviceUID, audioObjectID: audioObjectID),
                  !uid.isEmpty
            else {
                return nil
            }

            let name = stringProperty(kAudioObjectPropertyName, audioObjectID: audioObjectID) ?? uid
            guard !seen.contains(uid) else {
                return nil
            }
            seen.insert(uid)
            return OutputSoundDevice(id: uid, name: name)
        }
        .sorted { $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending }
    }

    private static func hasOutputStreams(_ audioObjectID: AudioObjectID) -> Bool {
        var address = AudioObjectPropertyAddress(
            mSelector: kAudioDevicePropertyStreams,
            mScope: kAudioDevicePropertyScopeOutput,
            mElement: kAudioObjectPropertyElementMain
        )
        var dataSize: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(audioObjectID, &address, 0, nil, &dataSize) == noErr else {
            return false
        }
        return dataSize >= MemoryLayout<AudioStreamID>.size
    }

    private static func stringProperty(
        _ selector: AudioObjectPropertySelector,
        audioObjectID: AudioObjectID
    ) -> String? {
        var address = AudioObjectPropertyAddress(
            mSelector: selector,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var value: CFString = "" as CFString
        var dataSize = UInt32(MemoryLayout<CFString>.size)
        let status = withUnsafeMutablePointer(to: &value) { pointer in
            AudioObjectGetPropertyData(audioObjectID, &address, 0, nil, &dataSize, pointer)
        }
        guard status == noErr else {
            return nil
        }
        return value as String
    }
}

public struct SignalPathDisplay: Equatable {
    public let monitorOutputDevice: String
    public let sonicSphereOutputDevice: String

    public init(outputSoundDevice: String) {
        self.monitorOutputDevice = OutputSoundDevice.systemDefault.name
        self.sonicSphereOutputDevice = outputSoundDevice
    }

    public init(monitorOutputDevice: String, sonicSphereOutputDevice: String) {
        self.monitorOutputDevice = monitorOutputDevice
        self.sonicSphereOutputDevice = sonicSphereOutputDevice
    }

    public var outputSoundDevice: String {
        sonicSphereOutputDevice
    }

    public static func make(
        profile: ActiveProfile,
        devices: [OutputSoundDevice]
    ) -> SignalPathDisplay {
        let sonicSphereDevice = OutputSoundDeviceResolver.displayName(
            selectedDeviceID: profile.productionCoreAudioDeviceUID,
            nameSnapshot: profile.productionCoreAudioDeviceNameSnapshot,
            devices: devices
        )
        let monitorDevice = OutputSoundDeviceResolver.displayName(
            selectedDeviceID: profile.monitorCoreAudioDeviceUID,
            nameSnapshot: profile.monitorCoreAudioDeviceNameSnapshot,
            devices: devices
        )
        return SignalPathDisplay(
            monitorOutputDevice: monitorDevice,
            sonicSphereOutputDevice: sonicSphereDevice
        )
    }
}
