import CueScreensCore
import XCTest

final class SlideSequenceTests: XCTestCase {
    func testSkipsDisabledSlidesInEitherDirection() {
        let enabled = [true, false, false, true]
        XCTAssertEqual(SlideSequence.firstEnabled(count: enabled.count, from: 1, step: 1) { enabled[$0] }, 3)
        XCTAssertEqual(SlideSequence.firstEnabled(count: enabled.count, from: 2, step: -1) { enabled[$0] }, 0)
        XCTAssertNil(SlideSequence.firstEnabled(count: enabled.count, from: 4, step: 1) { enabled[$0] })
        XCTAssertNil(SlideSequence.firstEnabled(count: enabled.count, from: 1, step: 0) { enabled[$0] })
    }

    func testMacEditingCanRemoveTheOnlySlide() {
        XCTAssertTrue(SlideSequence.canRemove(count: 1, at: 0))
        XCTAssertFalse(SlideSequence.canRemove(count: 1, at: 1))
    }
}
