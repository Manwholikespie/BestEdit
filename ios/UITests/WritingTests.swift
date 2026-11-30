import XCTest

final class WritingTests: XCTestCase {
    override func setUp() {
        super.setUp()
        continueAfterFailure = false
        XCUIDevice.shared.orientation = .portrait
    }

    func testRichTextAcrossResizeAndReopen() throws {
        let app = XCUIApplication()
        app.launch()
        let name = "Writing test " + UUID().uuidString.prefix(8)
        create(name, format: "New Rich Text", in: app)
        let editor = app.textViews["documentText"]
        editor.tap()
        editor.typeText("One two three")
        XCTAssertEqual(app.staticTexts["wordCount"].label, "3 words")
        checkTimerControls(in: app)
        XCUIDevice.shared.orientation = .landscapeLeft
        defer { XCUIDevice.shared.orientation = .portrait }
        editor.typeText(" four")
        XCTAssertEqual(app.staticTexts["wordCount"].label, "4 words")
        app.buttons["Writing statistics"].tap()
        XCTAssertTrue(app.navigationBars["Writing Statistics"].waitForExistence(timeout: 5))
        app.buttons["Year"].tap()
        XCTAssertTrue(app.buttons["Year"].isSelected)
        app.buttons["Done"].tap()

        XCUIDevice.shared.press(.home)
        XCTAssertTrue(app.wait(for: .runningBackground, timeout: 10))
        app.activate()
        XCTAssertTrue(app.wait(for: .runningForeground, timeout: 10))
        let paused = XCTNSPredicateExpectation(
            predicate: NSPredicate(format: "value == %@", "Paused"),
            object: app.buttons["writingTimer"])
        XCTAssertEqual(XCTWaiter.wait(for: [paused], timeout: 5), .completed)
        app.buttons["Documents"].tap()
        reopen(name + ".rtf", in: app)
        XCTAssertEqual(editor.value as? String, "One two three four")
    }

    func testPlainTextPersistsAcrossLaunch() {
        let app = XCUIApplication()
        app.launch()
        let name = "Plain test " + UUID().uuidString.prefix(8)
        create(name, format: "New Plain Text", in: app)
        let editor = app.textViews["documentText"]
        editor.tap()
        editor.typeText("A plain draft.")
        app.buttons["Documents"].tap()
        app.terminate()
        app.launch()
        reopen(name + ".txt", in: app)
        XCTAssertEqual(editor.value as? String, "A plain draft.")
    }

    func testEditFileOpenedFromOutsideBestEdit() throws {
        let app = XCUIApplication()
        let url = FileManager.default.temporaryDirectory
            .appendingPathComponent(UUID().uuidString).appendingPathExtension("rtf")
        try Data(#"{\rtf1\ansi\deff0{\fonttbl{\f0 Helvetica;}}\f0\fs24 An existing draft}"#.utf8)
            .write(to: url)
        defer { try? FileManager.default.removeItem(at: url) }
        app.open(url)
        let editor = app.textViews["documentText"]
        XCTAssertTrue(editor.waitForExistence(timeout: 5), app.debugDescription)
        XCTAssertEqual(editor.value as? String, "An existing draft")
        XCTAssertEqual(app.staticTexts["wordCount"].label, "3 words")
        editor.tap()
        editor.typeText(" revised")
        let expected = try XCTUnwrap(editor.value as? String)
        app.buttons["Documents"].tap()
        XCTAssertTrue(app.buttons["New document"].waitForExistence(timeout: 5))
        let saved = try NSAttributedString(
            url: url, options: [.documentType: NSAttributedString.DocumentType.rtf],
            documentAttributes: nil)
        XCTAssertEqual(saved.string, expected)
        XCTAssertTrue(saved.string.contains("revised"))
    }

    private func checkTimerControls(in app: XCUIApplication) {
        let timer = app.buttons["writingTimer"]
        timer.tap()
        app.buttons["Pause Timer"].tap()
        XCTAssertEqual(timer.value as? String, "Paused")
        timer.tap()
        app.buttons["Start Timer"].tap()
        XCTAssertEqual(timer.value as? String, "Running")
    }

    private func reopen(_ filename: String, in app: XCUIApplication) {
        let list = app.collectionViews.firstMatch
        XCTAssertTrue(list.waitForExistence(timeout: 5))
        let draft = app.buttons[filename]
        let deadline = Date.now.addingTimeInterval(20)
        while !draft.isHittable && Date.now < deadline {
            list.swipeUp(velocity: .slow)
        }
        XCTAssertTrue(draft.isHittable, "Could not find \(filename) in the document list")
        draft.tap()
    }

    private func create(_ name: String, format: String, in app: XCUIApplication) {
        app.buttons["New document"].tap()
        app.buttons[format].tap()
        let alert = app.alerts["New Document"]
        alert.textFields.firstMatch.tap()
        alert.textFields.firstMatch.typeText(name)
        alert.buttons["Create"].tap()
        XCTAssertTrue(
            app.textViews["documentText"].waitForExistence(timeout: 5), app.debugDescription)
    }
}
