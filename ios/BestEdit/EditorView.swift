import SwiftUI
import UIKit

struct EditorView: View {
    @Environment(\.horizontalSizeClass) private var width
    @ObservedObject var file: DraftFile
    let editable: Bool
    let close: () -> Void
    @StateObject private var keyboard = EditorKeyboard()
    @State private var selectedCount: Int64?
    @State private var hasVerticalBar = false
    @AppStorage("showsFormattingBar") private var showsFormattingBar = true
    @State private var showStatistics = false

    var body: some View {
        let document = file.draft
        VStack(spacing: 0) {
            DocumentTextView(
                file: file, document: document, editable: editable, selectedCount: $selectedCount,
                showsFormattingBar: showsFormattingBar, keyboard: keyboard,
                hasVerticalBar: $hasVerticalBar
            )
            .frame(maxWidth: .infinity, maxHeight: .infinity)
            .background(alignment: .top) {
                if showsFormattingBar && document.type == .rtf {
                    Color(uiColor: .secondarySystemBackground)
                        .frame(height: FormattingBar.barHeight)
                        .ignoresSafeArea(.container, edges: .horizontal)
                }
            }

            HStack(spacing: width == .regular ? 12 : 2) {
                if !hasVerticalBar { navigationButton }

                let words = selectedCount ?? document.count.nWord
                Text(
                    "\(words.formatted()) \(words == 1 ? "word" : "words")\(selectedCount == nil ? "" : " selected")"
                )
                .accessibilityIdentifier("wordCount")
                if width == .regular, selectedCount == nil {
                    Text("\(document.count.nChar.formatted()) characters")
                        .foregroundStyle(.secondary)
                }
                Spacer(minLength: 2)
                if !hasVerticalBar && document.type == .rtf { formatButton }
                TimerMenu(file: file)
                Button {
                    showStatistics = true
                } label: {
                    Image(systemName: "chart.bar").frame(width: 44, height: 44)
                }
                .accessibilityLabel("Writing statistics")
            }
            .font(.subheadline)
            .padding(.leading, hasVerticalBar || width == .regular ? 16 : 4)
            .padding(.trailing, width == .regular ? 16 : 4)
            .background(.bar, ignoresSafeAreaEdges: .horizontal)
        }
        .ignoresSafeArea(.container, edges: hasVerticalBar ? [.top, .bottom] : .bottom)
        .navigationTitle("")
        .navigationBarTitleDisplayMode(.inline)
        .toolbar(removing: .title)
        .toolbarVisibility(hasVerticalBar ? .visible : .hidden, for: .navigationBar)
        .toolbar {
            if hasVerticalBar {
                ToolbarItem(placement: .topBarLeading) { navigationButton }
                if document.type == .rtf {
                    ToolbarItem(placement: .topBarTrailing) { formatButton }
                }
            }
        }
        .sheet(isPresented: $showStatistics) { StatisticsView() }
    }

    private var navigationButton: some View {
        Button {
            if keyboard.isVisible { keyboard.dismiss() } else { close() }
        } label: {
            controlIcon(keyboard.isVisible ? "checkmark" : "chevron.backward")
        }
        .accessibilityLabel(keyboard.isVisible ? "Dismiss keyboard" : "Documents")
    }

    private var formatButton: some View {
        Button {
            showsFormattingBar.toggle()
        } label: {
            controlIcon("textformat")
        }
        .accessibilityLabel(showsFormattingBar ? "Hide formatting bar" : "Show formatting bar")
    }

    private func controlIcon(_ symbol: String) -> some View {
        Image(systemName: symbol)
            .frame(minWidth: hasVerticalBar ? nil : 44, minHeight: hasVerticalBar ? nil : 44)
            .contentShape(Rectangle())
    }
}

private struct TimerMenu: View {
    let file: DraftFile
    @ObservedObject private var session = WritingSession.shared

    @State private var showingControls = false

    var body: some View {
        Button {
            showingControls = true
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
        .confirmationDialog("Writing timer", isPresented: $showingControls) {
            Button(beTimerIsRunning() != 0 ? "Pause Timer" : "Start Timer") {
                session.toggleTimer(for: file)
            }
            Button("Reset Timer") { beTimerReset() }
            Button(beTimerIsAuto() != 0 ? "Turn Off Automatic Timing" : "Turn On Automatic Timing")
            {
                beTimerSetAuto(beTimerIsAuto() == 0 ? 1 : 0)
            }
            Button("Cancel", role: .cancel) {}
        }
    }
}

private struct DocumentTextView: UIViewRepresentable {
    let file: DraftFile
    let document: WritingDocument
    let editable: Bool
    @Binding var selectedCount: Int64?
    let showsFormattingBar: Bool
    let keyboard: EditorKeyboard
    @Binding var hasVerticalBar: Bool

    func makeCoordinator() -> Coordinator { Coordinator(self) }

    func makeUIView(context: Context) -> EditorPane {
        let pane = EditorPane()
        pane.verticalBarChanged = { [binding = $hasVerticalBar] visible in
            if binding.wrappedValue != visible { binding.wrappedValue = visible }
        }
        let view = pane.textView
        view.accessibilityLabel = "Document text"
        view.accessibilityIdentifier = "documentText"
        view.allowsEditingTextAttributes = document.type == .rtf
        view.isFindInteractionEnabled = true
        view.alwaysBounceVertical = true
        view.textContainerInset = UIEdgeInsets(top: 20, left: 15, bottom: 20, right: 15)
        keyboard.textView = view
        view.delegate = context.coordinator
        context.coordinator.formattingBar = pane.formattingBar
        return pane
    }

    func updateUIView(_ pane: EditorPane, context: Context) {
        let view = pane.textView
        pane.formattingBar.isHidden = document.type != .rtf || !showsFormattingBar
        pane.formattingBar.isUserInteractionEnabled = editable
        let coordinator = context.coordinator
        coordinator.parent = self
        if view.isEditable != editable { view.isEditable = editable }
        // Keep the live input session (including marked text and the selection)
        // when a timer tick, a resize, or the editor's own edit reaches SwiftUI.
        guard coordinator.displayed !== document.text else { return }
        coordinator.displayed = document.text
        view.delegate = nil
        if document.type == .rtf && document.text.length > 0 {
            view.attributedText = document.text
        } else {
            view.text = document.text.string
            let font = EditorFont.preferred
            view.font = font
            view.typingAttributes[.font] = font
            view.adjustsFontForContentSizeCategory = document.type == .plainText
        }
        pane.formattingBar.refresh()
        view.delegate = coordinator
    }

    final class Coordinator: NSObject, UITextViewDelegate {
        var parent: DocumentTextView
        weak var formattingBar: FormattingBar?
        var displayed: NSAttributedString?

        init(_ parent: DocumentTextView) { self.parent = parent }

        func textViewDidBeginEditing(_ textView: UITextView) {
            parent.keyboard.editingBegan()
        }

        func textViewDidEndEditing(_ textView: UITextView) {
            parent.keyboard.editingEnded()
        }

        func textViewDidChange(_ textView: UITextView) {
            var updated = parent.file.draft
            let previous = updated.count.nWord
            let changedCharacters = updated.text.string != textView.text
            updated.replaceText(textView.attributedText)
            displayed = updated.text
            parent.file.edit(updated)
            if changedCharacters {
                WritingSession.shared.recordEdit(
                    in: parent.file, wordDelta: updated.count.nWord - previous)
            }
            textViewDidChangeSelection(textView)
        }

        func textViewDidChangeSelection(_ textView: UITextView) {
            formattingBar?.refresh()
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

@MainActor
private final class EditorKeyboard: NSObject, ObservableObject {
    weak var textView: UITextView?
    @Published private(set) var isVisible = false

    override init() {
        super.init()
        let center = NotificationCenter.default
        center.addObserver(
            self, selector: #selector(frameChanged),
            name: UIResponder.keyboardWillChangeFrameNotification, object: nil)
        center.addObserver(
            self, selector: #selector(frameChanged), name: UIResponder.keyboardWillHideNotification,
            object: nil)
    }

    func editingBegan() {
        if let window = textView?.window {
            updateVisibleHeight(window.keyboardLayoutGuide.layoutFrame.height, in: window)
        }
    }

    func editingEnded() { if isVisible { isVisible = false } }

    func dismiss() { textView?.resignFirstResponder() }

    @objc private func frameChanged(_ note: Notification) {
        guard let view = textView, view.isFirstResponder, let window = view.window,
            let screen = window.windowScene?.screen,
            (note.object as? UIScreen).map({ $0 === screen }) ?? true,
            note.userInfo?[UIResponder.keyboardIsLocalUserInfoKey] as? Bool != false
        else { return }
        if note.name == UIResponder.keyboardWillHideNotification {
            editingEnded()
        } else if let frame = note.userInfo?[UIResponder.keyboardFrameEndUserInfoKey] as? CGRect {
            let local = screen.coordinateSpace.convert(frame, to: window)
            updateVisibleHeight(window.bounds.intersection(local).height, in: window)
        }
    }

    private func updateVisibleHeight(_ height: CGFloat, in window: UIWindow) {
        // A hardware keyboard can leave its shortcut strip and home inset on
        // screen even though the software keys have been put away.
        let visible = height > window.safeAreaInsets.bottom + 64
        if visible != isVisible { isVisible = visible }
    }
}
