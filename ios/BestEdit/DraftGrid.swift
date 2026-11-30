import SwiftUI
import UniformTypeIdentifiers

struct DraftItem: Identifiable, Equatable {
    let url: URL
    let type: UTType
    let modified: Date?
    let size: Int?
    var id: URL { url }

    static let resourceKeys: Set<URLResourceKey> = [
        .isRegularFileKey, .contentTypeKey, .contentModificationDateKey, .fileSizeKey
    ]

    init?(url: URL) {
        guard let info = try? url.resourceValues(forKeys: Self.resourceKeys),
            info.isRegularFile == true, let type = info.contentType,
            type.conforms(to: .rtf) || type.conforms(to: .plainText)
        else { return nil }
        self.url = url
        self.type = type.conforms(to: .rtf) ? .rtf : .plainText
        modified = info.contentModificationDate
        size = info.fileSize
    }
}

private struct DraftPreview {
    let excerpt: AttributedString
    let words: Int64

    init(_ document: WritingDocument) {
        words = document.count.nWord
        let prefix = document.text.string.prefix(400)
        let range = NSRange(prefix.startIndex..<prefix.endIndex, in: document.text.string)
        let sample = document.text.attributedSubstring(from: range)
        var result = AttributedString()
        sample.enumerateAttributes(in: NSRange(location: 0, length: sample.length)) {
            attrs, run, _ in
            var part = AttributedString((sample.string as NSString).substring(with: run))
            if let font = attrs[.font] as? UIFont {
                part.font = Font(font.withSize(min(24, max(10, font.pointSize * 0.85))))
            }
            if (attrs[.underlineStyle] as? NSNumber)?.intValue ?? 0 != 0 {
                part.underlineStyle = .single
            }
            result += part
        }
        excerpt = result
    }
}

// Serialize thumbnail reads off the main thread. A card only requests its
// contents when the lazy grid brings it on screen.
private actor PreviewReader {
    static let shared = PreviewReader()

    func read(_ item: DraftItem) throws -> DraftPreview {
        try Task.checkCancellation()
        var result: Result<DraftPreview, Error>?
        var error: NSError?
        NSFileCoordinator().coordinate(readingItemAt: item.url, error: &error) { url in
            result = Result {
                let document = try WritingDocument(type: item.type, data: Data(contentsOf: url))
                return DraftPreview(document)
            }
        }
        if let error { throw error }
        guard let result else { throw CocoaError(.fileReadUnknown) }
        return try result.get()
    }
}

struct DraftGrid: View {
    let files: [DraftItem]
    let open: (URL) -> Void

    var body: some View {
        ScrollView {
            LazyVGrid(
                columns: [GridItem(.adaptive(minimum: 152, maximum: 240), spacing: 18)],
                alignment: .leading, spacing: 24
            ) {
                ForEach(files) { item in
                    DraftCard(item: item) { open(item.url) }
                }
            }
            .padding()
        }
        .background(Color(uiColor: .systemGroupedBackground))
        .accessibilityIdentifier("draftGrid")
    }
}

private struct DraftCard: View {
    let item: DraftItem
    let open: () -> Void
    @State private var preview: DraftPreview?
    @State private var failed = false
    @State private var seconds = 0

    var body: some View {
        Button(action: open) {
            VStack(alignment: .leading, spacing: 7) {
                RoundedRectangle(cornerRadius: 6)
                    .fill(Color(uiColor: .secondarySystemGroupedBackground))
                    .aspectRatio(0.85, contentMode: .fit)
                    .overlay(alignment: .topLeading) {
                        if let preview {
                            Text(preview.excerpt)
                                .font(.system(size: 13))
                                .multilineTextAlignment(.leading)
                                .padding(14)
                        } else if failed {
                            Text("Preview unavailable").font(.caption).foregroundStyle(.secondary)
                                .padding(14)
                        }
                    }
                    .clipShape(.rect(cornerRadius: 6))
                    .shadow(color: .black.opacity(0.12), radius: 2, y: 1)
                    .accessibilityHidden(true)
                Text(item.url.lastPathComponent)
                    .font(.headline).lineLimit(1)
                HStack(spacing: 6) {
                    if let preview {
                        Text(
                            "\(preview.words.formatted()) \(preview.words == 1 ? "word" : "words")")
                    }
                    Label(
                        Duration.seconds(seconds).formatted(
                            .time(pattern: seconds < 3600 ? .minuteSecond : .hourMinuteSecond)),
                        systemImage: "stopwatch")
                }
                .font(.caption).foregroundStyle(.secondary)
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityIdentifier(item.url.lastPathComponent)
        .accessibilityLabel(item.url.lastPathComponent)
        .accessibilityValue(accessibilitySummary)
        .task(id: item) {
            do {
                seconds = Int(DraftTime.seconds(for: DraftTime.key(for: item.url)))
                let fetched = try await PreviewReader.shared.read(item)
                try Task.checkCancellation()
                preview = fetched
                failed = false
            } catch {
                guard !Task.isCancelled else { return }
                preview = nil
                failed = true
            }
        }
    }

    private var accessibilitySummary: String {
        guard let preview else { return failed ? "Preview unavailable" : "" }
        let time = Duration.seconds(seconds).formatted(
            .units(allowed: [.hours, .minutes, .seconds]))
        return
            "\(preview.words) \(preview.words == 1 ? "word" : "words"), \(time) writing. \(String(preview.excerpt.characters))"
    }
}
