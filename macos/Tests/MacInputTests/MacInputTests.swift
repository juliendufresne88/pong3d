import MacInput
import XCTest

final class MacInputTests: XCTestCase {
    func testMacInputSuite() {
        XCTAssertEqual(MacInputChecks.run(), 0)
    }
}
