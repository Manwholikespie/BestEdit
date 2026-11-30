import SwiftUI
import UIKit

struct EditorView: View {
    @Environment(\.horizontalSizeClass) private var width
    @Binding var document: WritingDocument
    let editable: Bool
    @State private var selectedCount: Int64?
    @State private var showStatistics = false

    var body: some View {
        DocumentTextView(document: $document, editable: editable, selectedCount: $selectedCount)
            .frame(maxWidth: 760)
            .frame(maxWidth: .infinity)
            .safeAreaInset(edge: .bottom, spacing: 0) {
                HStack {
                    let words = selectedCount ?? document.count.nWord
                    Text(
                        "\(words.formatted()) \(words == 1 ? "word" : "words")\(selectedCount == nil ? "" : " selected")"
                    )
                    .accessibilityIdentifier("wordCount")
                    if width == .regular, selectedCount == nil {
                        Text("\(document.count.nChar.formatted()) characters")
                            .foregroundStyle(.secondary)
                    }
                    Spacer()
                    TimerMenu()
                    Button("Writing statistics", systemImage: "chart.bar") {
                        showStatistics = true
                    }
                    .labelStyle(.iconOnly)
                    .frame(minWidth: 44, minHeight: 44)
                }
                .font(.subheadline)
                .padding(.horizontal)
                .frame(maxWidth: 760)
                .frame(maxWidth: .infinity)
                .background(.bar)
            }
            .sheet(isPresented: $showStatistics) { StatisticsView() }
    }
}

private struct TimerMenu: View {
    @ObservedObject private var session = WritingSession.shared

    var body: some View {
        Menu {
            Button(beTimerIsRunning() != 0 ? "Pause Timer" : "Start Timer") { beTimerToggle() }
            Button("Reset Timer") { beTimerReset() }
            Toggle(
                "Start and pause automatically",
                isOn: Binding(
                    get: { beTimerIsAuto() != 0 },
                    set: { beTimerSetAuto($0 ? 1 : 0) }))
        } label: {
            Label(
                session.elapsed,
                systemImage: beTimerIsRunning() != 0 ? "stopwatch.fill" : "stopwatch"
            )
            .monospacedDigit()
            .frame(minHeight: 44)
        }
        .accessibilityLabel("Writing timer, \(session.elapsed)")
        .accessibilityValue(beTimerIsRunning() != 0 ? "Running" : "Paused")
        .accessibilityIdentifier("writingTimer")
    }
}

private struct DocumentTextView: UIViewRepresentable {
    @Binding var document: WritingDocument
    let editable: Bool
    @Binding var selectedCount: Int64?

    func makeCoordinator() -> Coordinator { Coordinator(self) }

    func makeUIView(context: Context) -> UITextView {
        let view = UITextView(usingTextLayoutManager: true)
        view.accessibilityLabel = "Document text"
        view.accessibilityIdentifier = "documentText"
        view.allowsEditingTextAttributes = document.type == .rtf
        view.usesStandardTextScaling = document.type == .rtf
        view.isFindInteractionEnabled = true
        view.alwaysBounceVertical = true
        view.textContainerInset = UIEdgeInsets(top: 20, left: 15, bottom: 20, right: 15)
        view.delegate = context.coordinator
        return view
    }

    func updateUIView(_ view: UITextView, context: Context) {
        let coordinator = context.coordinator
        coordinator.parent = self
        view.isEditable = editable
        // Keep the live input session (including marked text and the selection)
        // when a timer tick, a resize, or the editor's own edit reaches SwiftUI.
        guard coordinator.displayed !== document.text else { return }
        coordinator.displayed = document.text
        view.delegate = nil
        if document.type == .rtf && document.text.length > 0 {
            view.attributedText = document.text
        } else {
            view.text = document.text.string
            view.font = UIFont.preferredFont(forTextStyle: .body)
            view.adjustsFontForContentSizeCategory = true
        }
        view.delegate = coordinator
    }

    final class Coordinator: NSObject, UITextViewDelegate {
        var parent: DocumentTextView
        var displayed: NSAttributedString?

        init(_ parent: DocumentTextView) { self.parent = parent }

        func textViewDidChange(_ textView: UITextView) {
            var updated = parent.document
            let previous = updated.count.nWord
            let changedCharacters = updated.text.string != textView.text
            updated.replaceText(textView.attributedText)
            displayed = updated.text
            parent.document = updated
            if changedCharacters {
                WritingSession.shared.recordEdit(wordDelta: updated.count.nWord - previous)
            }
            textViewDidChangeSelection(textView)
        }

        func textViewDidChangeSelection(_ textView: UITextView) {
            let text = textView.text as NSString
            let range = NSIntersectionRange(
                textView.selectedRange, NSRange(location: 0, length: text.length))
            if range.length == 0 {
                parent.selectedCount = nil
            } else {
                let selection = text.substring(with: range)
                parent.selectedCount = WritingDocument.countWords(selection).nWord
            }
        }
    }
}
