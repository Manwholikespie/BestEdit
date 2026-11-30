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
        app.buttons["Hide formatting bar"].tap()
        XCTAssertFalse(app.buttons["Bold"].exists)
        app.buttons["Show formatting bar"].tap()
        XCTAssertTrue(app.buttons["Bold"].isHittable)
        checkTimerControls(in: app)
        XCUIDevice.shared.orientation = .landscapeLeft
        defer { XCUIDevice.shared.orientation = .portrait }
        app.buttons["Bold"].tap()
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
        leaveEditor(in: app)
        let card = findCard(name + ".rtf", in: app)
        let zero = Duration.seconds(0).formatted(.units(allowed: [.hours, .minutes, .seconds]))
        let hasTime = NSPredicate(
            format: "value BEGINSWITH %@ AND NOT (value BEGINSWITH %@)", "4 words, ",
            "4 words, " + zero + " writing.")
        XCTAssertEqual(
            XCTWaiter.wait(
                for: [XCTNSPredicateExpectation(predicate: hasTime, object: card)], timeout: 5),
            .completed)
        card.tap()
        XCTAssertEqual(editor.value as? String, "One two three four")
    }

    func testPlainTextPersistsAcrossLaunch() {
        let app = XCUIApplication()
        app.launch()
        let name = "Plain test " + UUID().uuidString.prefix(8)
        create(name, format: "New Plain Text", in: app)
        XCTAssertFalse(app.navigationBars[name].exists)
        XCTAssertTrue(app.buttons["Documents"].isHittable)
        let footer = app.buttons["Writing statistics"]
        XCTAssertEqual(footer.frame.maxY, app.windows.firstMatch.frame.maxY, accuracy: 1)
        let editor = app.textViews["documentText"]
        editor.tap()
        XCTAssertFalse(app.buttons["Bold"].exists)
        editor.typeText("A plain draft.")
        let done = app.buttons["Dismiss keyboard"]
        XCTAssertTrue(done.waitForExistence(timeout: 5))
        // The keyboard's accessibility frame can exclude the prediction strip.
        XCTAssertLessThanOrEqual(footer.frame.maxY, app.keyboards.firstMatch.frame.minY + 1)
        done.tap()
        XCTAssertTrue(app.buttons["Documents"].waitForExistence(timeout: 5))
        XCTAssertEqual(footer.frame.maxY, app.windows.firstMatch.frame.maxY, accuracy: 1)
        XCTAssertEqual(editor.value as? String, "A plain draft.")
        app.buttons["Documents"].tap()
        app.terminate()
        app.launch()
        let card = findCard(name + ".txt", in: app)
        let loaded = XCTNSPredicateExpectation(
            predicate: NSPredicate(format: "value CONTAINS %@", "3 words"), object: card)
        XCTAssertEqual(XCTWaiter.wait(for: [loaded], timeout: 8), .completed)
        XCTAssertTrue((card.value as? String)?.contains("A plain draft.") == true)
        card.tap()
        XCTAssertEqual(editor.value as? String, "A plain draft.")
    }

    func testNewDraftRemembersFontFamily() throws {
        let app = XCUIApplication()
        app.launch()
        create("Font test " + UUID().uuidString.prefix(8), format: "New Rich Text", in: app)
        let font = app.buttons["Font"]
        let initialFamily = font.value as? String ?? "Helvetica"
        let family = initialFamily == "Arial" ? "Avenir" : "Arial"
        let size = app.buttons["Font size"]
        XCTAssertEqual(size.frame.width, 44, accuracy: 1)
        font.tap()
        app.buttons[family].tap()
        app.textViews["documentText"].typeText("First draft")
        leaveEditor(in: app)
        app.terminate()
        app.launch()
        create("Font test " + UUID().uuidString.prefix(8), format: "New Rich Text", in: app)
        XCTAssertEqual(font.value as? String, family)
        app.textViews["documentText"].tap()
        app.textViews["documentText"].typeText("Next draft")
        XCTAssertEqual(font.value as? String, family)
        font.tap()
        let menu = try XCTUnwrap(
            app.collectionViews.allElementsBoundByIndex.first { $0.buttons[family].exists })
        for _ in 0..<15 {
            if app.buttons[initialFamily].exists && app.buttons[initialFamily].isHittable { break }
            menu.swipeUp(velocity: .slow)
        }
        app.buttons[initialFamily].tap()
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
        editor.press(forDuration: 1)
        if app.menuItems["Select All"].exists {
            app.menuItems["Select All"].tap()
        } else {
            app.buttons["Select All"].firstMatch.tap()
        }
        app.buttons["Underline"].tap()
        app.buttons["Font size"].tap()
        app.buttons["24"].tap()
        if app.buttons["Paragraph alignment"].exists { app.buttons["Paragraph alignment"].tap() }
        app.buttons["Center"].tap()
        let expected = try XCTUnwrap(editor.value as? String)
        leaveEditor(in: app)
        XCTAssertTrue(app.buttons["New document"].waitForExistence(timeout: 5))
        let saved = try NSAttributedString(
            url: url,
            options: [
                .documentType: NSAttributedString.DocumentType.rtf,
                .targetTextScaling: NSTextScalingType.standard.rawValue
            ],
            documentAttributes: nil)
        XCTAssertEqual(saved.string, expected)
        XCTAssertTrue(saved.string.contains("revised"))
        let attributes = saved.attributes(at: 2, effectiveRange: nil)
        XCTAssertEqual((attributes[.font] as? UIFont)?.pointSize, 24)
        XCTAssertEqual((attributes[.paragraphStyle] as? NSParagraphStyle)?.alignment, .center)
        XCTAssertEqual(
            saved.attribute(.underlineStyle, at: 2, effectiveRange: nil) as? Int,
            NSUnderlineStyle.single.rawValue)
    }

    private func leaveEditor(in app: XCUIApplication) {
        let done = app.buttons["Dismiss keyboard"]
        if done.exists { done.tap() }
        app.buttons["Documents"].tap()
    }

    private func checkTimerControls(in app: XCUIApplication) {
        let timer = app.buttons["writingTimer"]
        timer.tap()
        app.buttons["Pause Timer"].tap()
        XCTAssertEqual(timer.value as? String, "Paused")
        XCTAssertTrue(app.buttons["Reset Timer"].waitForNonExistence(timeout: 5))
        timer.tap()
        app.buttons["Start Timer"].tap()
        XCTAssertEqual(timer.value as? String, "Running")
    }

    private func findCard(_ filename: String, in app: XCUIApplication) -> XCUIElement {
        let list = app.scrollViews["draftGrid"]
        XCTAssertTrue(list.waitForExistence(timeout: 5))
        let draft = app.buttons[filename]
        let deadline = Date.now.addingTimeInterval(20)
        while !draft.isHittable && Date.now < deadline {
            list.swipeUp(velocity: .slow)
        }
        XCTAssertTrue(draft.isHittable, "Could not find \(filename) in the document list")
        return draft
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
