import XCTest
@testable import VLC2SSGUICore

final class OutputSoundDeviceTests: XCTestCase {
    func testActiveProfileStoreCreatesDefaultProfile() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)

        let profile = try store.loadOrCreateDefault()

        XCTAssertEqual(profile, .standard)
        XCTAssertTrue(profile.monitorEnabled)
        XCTAssertEqual(profile.monitorDownmixPolicy, ActiveProfile.monitorDownmixPolicyID)
        XCTAssertEqual(profile.monitorCoreAudioDeviceUID, OutputSoundDevice.systemDefaultID)
        XCTAssertEqual(profile.productionCoreAudioDeviceUID, OutputSoundDevice.notSetID)
        XCTAssertTrue(FileManager.default.fileExists(atPath: profileURL.path))
    }

    func testActiveProfileStoreDefaultsSonicSphereToDanteWhenPresent() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let devices = [
            OutputSoundDevice.systemDefault,
            OutputSoundDevice(id: "built-in", name: "Mac Studio Speakers"),
            OutputSoundDevice(id: "dvs", name: "Dante Virtual Soundcard 64x64")
        ]

        let profile = try store.loadOrCreateDefault(devices: devices)

        XCTAssertEqual(profile.monitorCoreAudioDeviceUID, OutputSoundDevice.systemDefaultID)
        XCTAssertEqual(profile.productionCoreAudioDeviceUID, "dvs")
        XCTAssertEqual(profile.productionCoreAudioDeviceNameSnapshot, "Dante Virtual Soundcard 64x64")
    }

    func testActiveProfileStoreDefaultsSonicSphereToNotSetWithoutDante() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let devices = [
            OutputSoundDevice.systemDefault,
            OutputSoundDevice(id: "built-in", name: "Mac Studio Speakers")
        ]

        let profile = try store.loadOrCreateDefault(devices: devices)

        XCTAssertEqual(profile.productionCoreAudioDeviceUID, OutputSoundDevice.notSetID)
        XCTAssertEqual(profile.productionCoreAudioDeviceNameSnapshot, OutputSoundDevice.notSet.name)
    }

    func testActiveProfileStoreRoundTripsSelectedDevice() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let devices = [
            OutputSoundDevice.systemDefault,
            OutputSoundDevice(id: "device-uid-a", name: "Sonic Sphere Bridge")
        ]

        let profile = ActiveProfile.standard.updatingProductionDevice(id: "device-uid-a", devices: devices)
        try store.save(profile)

        let loaded = try store.loadProfile()
        XCTAssertEqual(loaded.productionCoreAudioDeviceUID, "device-uid-a")
        XCTAssertEqual(loaded.productionCoreAudioDeviceNameSnapshot, "Sonic Sphere Bridge")
        XCTAssertEqual(loaded.productionOutputChannelCount, 31)
    }

    func testActiveProfileStoreRoundTripsVUMeterStyle() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let profile = ActiveProfile.standard.updatingVUMeterStyle(.mirror)

        try store.save(profile)

        let loaded = try store.loadProfile()
        XCTAssertEqual(loaded.vuMeterStyle, .mirror)
    }

    func testActiveProfileDecodeDefaultsMissingVUMeterStyle() throws {
        let json = """
        {
          "schema_version" : 1,
          "renderer_id" : "auto",
          "renderer_mode" : "auto",
          "production_coreaudio_device_uid" : "system-default",
          "production_coreaudio_device_name_snapshot" : "System Default",
          "production_output_channel_start" : 0,
          "production_output_channel_count" : 31,
          "monitor_enabled" : false,
          "monitor_coreaudio_device_uid" : "system-default",
          "monitor_coreaudio_device_name_snapshot" : "System Default",
          "monitor_output_channel_start" : 0,
          "monitor_output_channel_count" : 2,
          "monitor_downmix_policy" : "stereo-vlc2ss-default",
          "sample_rate_policy" : "follow-vlc",
          "buffer_policy" : "vlc-default",
          "fallback_policy" : "fail-closed",
          "telemetry_enabled" : true
        }
        """

        let profile = try JSONDecoder().decode(ActiveProfile.self, from: Data(json.utf8))

        XCTAssertEqual(profile.vuMeterStyle, .prismGlow)
    }

    func testActiveProfileStoreMigratesOldSystemDefaultSonicSphereToDante() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let parent = profileURL.deletingLastPathComponent()
        try FileManager.default.createDirectory(at: parent, withIntermediateDirectories: true)
        try legacySystemDefaultProfileJSON.write(to: profileURL, atomically: true, encoding: .utf8)
        let devices = [
            OutputSoundDevice.systemDefault,
            OutputSoundDevice(id: "dvs", name: "Dante Virtual Soundcard 64x64")
        ]

        let profile = try store.loadOrCreateDefault(devices: devices)

        XCTAssertTrue(profile.monitorEnabled)
        XCTAssertEqual(profile.monitorDownmixPolicy, ActiveProfile.monitorDownmixPolicyID)
        XCTAssertEqual(profile.productionCoreAudioDeviceUID, "dvs")
        XCTAssertEqual(profile.productionCoreAudioDeviceNameSnapshot, "Dante Virtual Soundcard 64x64")
        let reloaded = try store.loadProfile(devices: devices)
        XCTAssertEqual(reloaded.productionCoreAudioDeviceUID, "dvs")
    }

    func testActiveProfileStoreMigratesOldSystemDefaultSonicSphereToNotSetWithoutDante() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let parent = profileURL.deletingLastPathComponent()
        try FileManager.default.createDirectory(at: parent, withIntermediateDirectories: true)
        try legacySystemDefaultProfileJSON.write(to: profileURL, atomically: true, encoding: .utf8)

        let profile = try store.loadOrCreateDefault(devices: [.systemDefault])

        XCTAssertTrue(profile.monitorEnabled)
        XCTAssertEqual(profile.monitorDownmixPolicy, ActiveProfile.monitorDownmixPolicyID)
        XCTAssertEqual(profile.productionCoreAudioDeviceUID, OutputSoundDevice.notSetID)
        XCTAssertEqual(profile.productionCoreAudioDeviceNameSnapshot, OutputSoundDevice.notSet.name)
    }

    func testActiveProfileRejectsSameDeviceOverlappingRoutes() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: "shared-device",
            productionOutputChannelStart: 0,
            productionOutputChannelCount: 31,
            monitorEnabled: true,
            monitorCoreAudioDeviceUID: "shared-device",
            monitorOutputChannelStart: 0,
            monitorOutputChannelCount: 2
        )

        XCTAssertThrowsError(try store.save(profile)) { error in
            XCTAssertEqual(
                error as? ActiveProfileValidationError,
                .productionMonitorChannelOverlap
            )
        }
        XCTAssertFalse(profile.routeContractIsValid)
        XCTAssertEqual(
            profile.routeContractStatus,
            "Production and Monitor routes overlap on the same CoreAudio device."
        )
        XCTAssertFalse(FileManager.default.fileExists(atPath: profileURL.path))
    }

    func testActiveProfileAllowsSameDeviceAdjacentRoutes() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: "shared-device",
            productionOutputChannelStart: 0,
            productionOutputChannelCount: 31,
            monitorEnabled: true,
            monitorCoreAudioDeviceUID: "shared-device",
            monitorOutputChannelStart: 31,
            monitorOutputChannelCount: 2
        )

        try store.save(profile)

        let loaded = try store.loadProfile()
        XCTAssertEqual(loaded.monitorOutputChannelStart, 31)
        XCTAssertEqual(loaded.monitorOutputChannelCount, 2)
        XCTAssertTrue(loaded.routeContractIsValid)
        XCTAssertEqual(loaded.routeContractStatus, "valid")
    }

    func testActiveProfileLoadRejectsOverlappingRoutes() throws {
        let profileURL = temporaryProfileURL()
        let store = ActiveProfileStore(profileURL: profileURL)
        let parent = profileURL.deletingLastPathComponent()
        try FileManager.default.createDirectory(at: parent, withIntermediateDirectories: true)
        let invalidProfile = ActiveProfile(
            productionCoreAudioDeviceUID: "shared-device",
            productionOutputChannelStart: 0,
            productionOutputChannelCount: 31,
            monitorEnabled: true,
            monitorCoreAudioDeviceUID: "shared-device",
            monitorOutputChannelStart: 0,
            monitorOutputChannelCount: 2
        )
        let data = try JSONEncoder().encode(invalidProfile)
        try data.write(to: profileURL)

        XCTAssertThrowsError(try store.loadProfile()) { error in
            XCTAssertEqual(
                error as? ActiveProfileValidationError,
                .productionMonitorChannelOverlap
            )
        }
    }

    func testSignalPathDisplayResolvesSelectedDeviceName() {
        let devices = [
            OutputSoundDevice.systemDefault,
            OutputSoundDevice(id: "device-uid-a", name: "Sonic Sphere Bridge")
        ]
        let profile = ActiveProfile.standard.updatingProductionDevice(id: "device-uid-a", devices: devices)

        let display = SignalPathDisplay.make(profile: profile, devices: devices)

        XCTAssertEqual(display.outputSoundDevice, "Sonic Sphere Bridge")
        XCTAssertEqual(display.sonicSphereOutputDevice, "Sonic Sphere Bridge")
        XCTAssertEqual(display.monitorOutputDevice, "System Default")
    }

    func testSignalPathDisplayUsesProfileSnapshotForMissingSelectedDevice() {
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: "missing-device",
            productionCoreAudioDeviceNameSnapshot: "Sonic Sphere Bridge"
        )

        let display = SignalPathDisplay.make(profile: profile, devices: [.systemDefault])

        XCTAssertEqual(display.outputSoundDevice, "Sonic Sphere Bridge (unavailable)")
        XCTAssertEqual(display.sonicSphereOutputDevice, "Sonic Sphere Bridge (unavailable)")
    }

    func testSignalPathDisplayResolvesMonitorAndSonicSphereOutputs() {
        let devices = [
            OutputSoundDevice.systemDefault,
            OutputSoundDevice(id: "monitor-device", name: "Desktop Monitor"),
            OutputSoundDevice(id: "sphere-device", name: "Sonic Sphere Bridge")
        ]
        let profile = ActiveProfile(
            productionCoreAudioDeviceUID: "sphere-device",
            productionCoreAudioDeviceNameSnapshot: "Sonic Sphere Bridge",
            monitorEnabled: true,
            monitorCoreAudioDeviceUID: "monitor-device",
            monitorCoreAudioDeviceNameSnapshot: "Desktop Monitor"
        )

        let display = SignalPathDisplay.make(profile: profile, devices: devices)

        XCTAssertEqual(display.monitorOutputDevice, "Desktop Monitor")
        XCTAssertEqual(display.sonicSphereOutputDevice, "Sonic Sphere Bridge")
    }

    func testSignalPathDisplayShowsNotSetForUnassignedSonicSphereOutput() {
        let display = SignalPathDisplay.make(profile: .standard, devices: [.systemDefault])

        XCTAssertEqual(display.monitorOutputDevice, "System Default")
        XCTAssertEqual(display.sonicSphereOutputDevice, "not set")
    }

    private func temporaryProfileURL() -> URL {
        let directory = FileManager.default.temporaryDirectory
            .appendingPathComponent(UUID().uuidString, isDirectory: true)
        return directory.appendingPathComponent("active-profile.json", isDirectory: false)
    }

    private var legacySystemDefaultProfileJSON: String {
        """
        {
          "schema_version" : 1,
          "renderer_id" : "auto",
          "renderer_mode" : "auto",
          "production_coreaudio_device_uid" : "system-default",
          "production_coreaudio_device_name_snapshot" : "System Default",
          "production_output_channel_start" : 0,
          "production_output_channel_count" : 31,
          "monitor_enabled" : false,
          "monitor_coreaudio_device_uid" : "system-default",
          "monitor_coreaudio_device_name_snapshot" : "System Default",
          "monitor_output_channel_start" : 0,
          "monitor_output_channel_count" : 2,
          "monitor_downmix_policy" : "stereo-vlc2ss-default",
          "sample_rate_policy" : "follow-vlc",
          "buffer_policy" : "vlc-default",
          "fallback_policy" : "fail-closed",
          "telemetry_enabled" : true
        }
        """
    }
}
