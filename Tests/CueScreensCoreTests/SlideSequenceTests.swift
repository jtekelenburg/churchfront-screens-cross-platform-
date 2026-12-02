import CueScreensCore
import Foundation
import XCTest

final class SlideSequenceTests: XCTestCase {
    func testSkipsDisabledSlidesInEitherDirection() {
        let enabled = [true, false, false, true]
        XCTAssertEqual(SlideSequence.firstEnabled(count: enabled.count, from: 1, step: 1) { enabled[$0] }, 3)
        XCTAssertEqual(SlideSequence.firstEnabled(count: enabled.count, from: 2, step: -1) { enabled[$0] }, 0)
        XCTAssertNil(SlideSequence.firstEnabled(count: enabled.count, from: 4, step: 1) { enabled[$0] })
        XCTAssertNil(SlideSequence.firstEnabled(count: enabled.count, from: 1, step: 0) { enabled[$0] })
    }

    func testArrangementPreservesRepeatsAndSkipsMissingGroups() {
        let verse = UUID()
        let chorus = UUID()
        XCTAssertEqual(SlideSequence.arrangedGroupIndices(groups: [verse, chorus, verse],
                                                          requests: [chorus, UUID(), verse, chorus]),
                       [1, 0, 1])
        XCTAssertEqual(SlideSequence.arrangedGroupIndices(groups: [verse], requests: []), [])
    }

    func testMacEditingCanRemoveTheOnlySlide() {
        XCTAssertTrue(SlideSequence.canRemove(count: 1, at: 0))
        XCTAssertFalse(SlideSequence.canRemove(count: 1, at: 1))
    }
}
