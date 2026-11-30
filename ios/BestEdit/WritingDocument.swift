import UIKit
import UniformTypeIdentifiers

struct WritingDocument {
    let type: UTType
    private(set) var text = NSAttributedString(string: "")
    private(set) var count = WordCounter()
    private var attributes: [NSAttributedString.DocumentAttributeKey: Any] = [:]

    init(type: UTType, data: Data = Data()) throws {
        self.type = type
        guard !data.isEmpty else { return }
        if type == .rtf {
            var metadata: NSDictionary?
            let repaired = data.withUnsafeBytes { (bytes: UnsafeRawBufferPointer) -> Data in
                var length: Int64 = 0
                guard
                    let buffer = beRtfRepair(
                        bytes.bindMemory(to: CChar.self).baseAddress,
                        Int64(bytes.count), &length)
                else { return data }
                return Data(bytesNoCopy: buffer, count: Int(length), deallocator: .free)
            }
            text = try NSAttributedString(
                data: repaired,
                options: [
                    .documentType: NSAttributedString.DocumentType.rtf,
                    // Untagged RTF from other editors uses desktop point sizes.
                    .sourceTextScaling: NSTextScalingType.standard.rawValue,
                    .targetTextScaling: NSTextScalingType.standard.rawValue
                ], documentAttributes: &metadata)
            attributes = metadata as? [NSAttributedString.DocumentAttributeKey: Any] ?? [:]
        } else {
            var decoded: NSString?
            if let utf8 = String(data: data, encoding: .utf8) {
                text = NSAttributedString(string: utf8)
            } else {
                NSString.stringEncoding(
                    for: data, encodingOptions: nil,
                    convertedString: &decoded, usedLossyConversion: nil)
                guard let decoded else { throw CocoaError(.fileReadInapplicableStringEncoding) }
                text = NSAttributedString(string: decoded as String)
            }
        }
        count = Self.countWords(text.string)
    }

    mutating func replaceText(_ value: NSAttributedString) {
        text = NSAttributedString(attributedString: value)
        count = Self.countWords(text.string)
    }

    static func countWords(_ string: String) -> WordCounter {
        var count = WordCounter()
        let utf16 = string as NSString
        var buffer = [UInt16](repeating: 0, count: min(2048, utf16.length))
        var offset = 0
        while offset < utf16.length {
            let length = min(buffer.count, utf16.length - offset)
            utf16.getCharacters(&buffer, range: NSRange(location: offset, length: length))
            beWordFeed(&count, buffer, Int32(length))
            offset += length
        }
        return count
    }

    func encoded() throws -> Data {
        if type == .plainText { return Data(text.string.utf8) }
        var metadata = attributes
        metadata[.documentType] = NSAttributedString.DocumentType.rtf
        metadata[.textScaling] = NSTextScalingType.standard.rawValue
        return try text.data(
            from: NSRange(location: 0, length: text.length),
            documentAttributes: metadata)
    }
}
