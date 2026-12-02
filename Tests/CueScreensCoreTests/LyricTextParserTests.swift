import CueScreensCore
import XCTest

final class LyricTextParserTests: XCTestCase {
    func testSectionsAndBlankLinesSplitLyrics() {
        let sections = LyricTextParser.parse("  First line  \r\nSecond line\r\n\r\nThird line\r\nchorus:\r\nSing together")
        XCTAssertEqual(sections.map(\.name), ["Verse 1", "Chorus"])
        XCTAssertEqual(sections.map(\.slides), [["First line\nSecond line", "Third line"], ["Sing together"]])
    }

    func testUTF8BOMMixedLineEndingsAndUnterminatedLastLine() {
        let sections = LyricTextParser.parse("\u{FEFF}[Verse]\r\nCafé\n🎵\r\n\r\nEncore")
        XCTAssertEqual(sections.map(\.name), ["Verse"])
        XCTAssertEqual(sections.map(\.slides), [["Café\n🎵", "Encore"]])
    }

    func testRepeatedSectionsUseUnicodeEquality() {
        let sections = LyricTextParser.parse("[Chorus]\nCafé\n[Chorus]\nCafe\u{301}")
        XCTAssertEqual(sections.count, 1)
        XCTAssertEqual(sections.first?.slides, ["Café"])
    }

    func testSlideLineLimitAndCustomSectionName() {
        let sections = LyricTextParser.parse("[Response]\nOne\nTwo\nThree", linesPerSlide: 2)
        XCTAssertEqual(sections.map(\.name), ["Response"])
        XCTAssertEqual(sections.map(\.slides), [["One\nTwo", "Three"]])
    }

    func testDuplicateWordsAndEmptySections() {
        let sections = LyricTextParser.parse("[Chorus]\nFirst\n[Chorus]\nFirst\n[Chorus]\nDifferent\n[Tag]")
        XCTAssertEqual(sections.map(\.name), ["Chorus", "Chorus"])
        XCTAssertEqual(sections.map(\.slides), [["First"], ["Different"]])
        XCTAssertTrue(LyricTextParser.parse("\n[Verse 1]\n").isEmpty)
    }
}
