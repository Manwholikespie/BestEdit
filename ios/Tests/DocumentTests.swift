import UIKit
import XCTest

@testable import BestEdit

final class DocumentTests: XCTestCase {
    @MainActor
    func testCaretTracksTypedGlyphsAcrossResize() throws {
        let pane = EditorPane()
        let view = pane.textView
        view.allowsEditingTextAttributes = true
        view.font = try XCTUnwrap(UIFont(name: "Helvetica", size: 17))
        view.textContainerInset = UIEdgeInsets(top: 20, left: 15, bottom: 20, right: 15)
        let line = "This is a test"
        view.insertText(line)
        for width in [360, 760] {
            pane.frame = CGRect(x: 0, y: 0, width: width, height: 280)
            pane.layoutIfNeeded()
            view.layoutIfNeeded()
            let start = view.caretRect(for: view.beginningOfDocument)
            let end = view.caretRect(for: view.endOfDocument)
            let glyphWidth = view.attributedText.size().width
            XCTAssertEqual(end.minX - start.minX, glyphWidth, accuracy: 1)
            XCTAssertEqual(end.minY, start.minY, accuracy: 1)
            XCTAssertEqual(end.height, try XCTUnwrap(view.font).lineHeight, accuracy: 2)
            let hit = try XCTUnwrap(
                view.closestPosition(to: CGPoint(x: start.minX + glyphWidth, y: end.midY)))
            XCTAssertEqual(view.offset(from: view.beginningOfDocument, to: hit), line.utf16.count)
        }
    }

    func testListEditsSurviveRepeatedSaves() throws {
        for (name, item) in [("wordlist", "First"), ("cocoalist", "Apples")] {
            let file = try XCTUnwrap(
                Bundle(for: Self.self).url(forResource: name, withExtension: "rtf"))
            var document = try WritingDocument(type: .rtf, data: Data(contentsOf: file))
            let original = document.text
            let range = (original.string as NSString).range(of: item)
            let oldStyle = try XCTUnwrap(
                original.attribute(
                    .paragraphStyle, at: range.location,
                    effectiveRange: nil) as? NSParagraphStyle)
            let list = try XCTUnwrap(oldStyle.textLists.first)
            let edit = NSMutableAttributedString(attributedString: original)
            edit.replaceCharacters(in: range, with: item + " revised")
            document.replaceText(edit)
            for _ in 0..<2 {
                document = try WritingDocument(type: .rtf, data: document.encoded())
                XCTAssertEqual(document.text.string, edit.string)
                let style =
                    document.text.attribute(
                        .paragraphStyle, at: range.location,
                        effectiveRange: nil) as? NSParagraphStyle
                XCTAssertEqual(style?.textLists.first?.markerFormat, list.markerFormat)
                let font =
                    document.text.attribute(.font, at: range.location, effectiveRange: nil)
                    as? UIFont
                XCTAssertEqual(font?.pointSize, 12)
            }
        }
    }

    func testRTFRepairAndDocumentAttributes() throws {
        let bytes = Data(
            #"{\rtf1\ansi\deff0{\fonttbl{\f0 Helvetica;}}\f0\fs24\paperw10000\paperh12000{\info{\author BestEdit}}A \b café\b0 .}"#
                .utf8)
        let document = try WritingDocument(type: .rtf, data: bytes)
        let copy = try WritingDocument(type: .rtf, data: document.encoded())
        XCTAssertEqual(copy.text.string, "A café.")
        let font = copy.text.attribute(.font, at: 2, effectiveRange: nil) as? UIFont
        XCTAssertTrue(font?.fontDescriptor.symbolicTraits.contains(.traitBold) == true)
        var attributes: NSDictionary?
        _ = try NSAttributedString(
            data: copy.encoded(), options: [.documentType: NSAttributedString.DocumentType.rtf],
            documentAttributes: &attributes)
        XCTAssertEqual(attributes?["NSAuthorDocumentAttribute"] as? String, "BestEdit")
    }

    func testPlainTextAndCounts() throws {
        let string = "naïve—one 📝\nwell-known"
        var document = try WritingDocument(type: .plainText, data: Data(string.utf8))
        XCTAssertEqual(document.count.nWord, 4)
        XCTAssertEqual(try document.encoded(), Data(string.utf8))
        let longWord = String(repeating: "a", count: 2047) + "📝b"
        document.replaceText(NSAttributedString(string: longWord))
        XCTAssertEqual(document.count.nWord, 1)
        XCTAssertEqual(document.count.nChar, Int64(longWord.count))
    }
}
