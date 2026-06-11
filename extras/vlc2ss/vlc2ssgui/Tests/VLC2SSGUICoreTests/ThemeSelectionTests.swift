import XCTest
@testable import VLC2SSGUICore

final class ThemeSelectionTests: XCTestCase {
    func testDefaultThemeMatchesOrbisonicDesignFamily() {
        XCTAssertEqual(OrbisonicColorScheme.defaultScheme, .daftPunkBow)
        XCTAssertEqual(OrbisonicColorScheme.defaultScheme.rawValue, "daftPunkBow")
    }

    func testThemeSelectionMigratesDisplayNamesAndLegacyValues() {
        XCTAssertEqual(OrbisonicColorScheme.from(rawValue: "Daft Punk Bow"), .daftPunkBow)
        XCTAssertEqual(OrbisonicColorScheme.from(rawValue: "Orbisonic Lab"), .lab)
        XCTAssertEqual(OrbisonicColorScheme.from(rawValue: "Ember Console"), .ember)
        XCTAssertEqual(OrbisonicColorScheme.from(rawValue: "rack-blue"), .rackBlue)
        XCTAssertEqual(OrbisonicColorScheme.from(rawValue: "unknown-theme"), .daftPunkBow)
    }

    func testAllBuiltInThemesHaveOperatorLabels() {
        XCTAssertEqual(OrbisonicColorScheme.allCases.count, 11)
        for scheme in OrbisonicColorScheme.allCases {
            XCTAssertFalse(scheme.rawValue.isEmpty)
            XCTAssertFalse(scheme.name.isEmpty)
            XCTAssertFalse(scheme.subtitle.isEmpty)
        }
    }
}
