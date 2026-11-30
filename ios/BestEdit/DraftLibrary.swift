import Combine
import SwiftUI
import UIKit
import UniformTypeIdentifiers

// UIDocument calls its snapshot and load methods on the main thread and
// coordinates background file access, autosave, and moves by file providers.
final class DraftFile: UIDocument, ObservableObject {
    let objectWillChange = ObservableObjectPublisher()
    private(set) var draft: WritingDocument {
        willSet { objectWillChange.send() }
    }
    private let accessURL: URL?

    init(url: URL, type: UTType) throws {
        draft = try WritingDocument(type: type)
        accessURL = url.startAccessingSecurityScopedResource() ? url : nil
        super.init(fileURL: url)
    }

    deinit {
        accessURL?.stopAccessingSecurityScopedResource()
    }

    override func load(fromContents contents: Any, ofType typeName: String?) throws {
        guard let data = contents as? Data else { throw CocoaError(.fileReadCorruptFile) }
        draft = try WritingDocument(type: draft.type, data: data)
    }

    override func contents(forType typeName: String) throws -> Any {
        try draft.encoded()
    }

    func edit(_ updated: WritingDocument) {
        draft = updated
        updateChangeCount(.done)
    }
}

struct DraftLibrary: View {
    @Environment(\.scenePhase) private var scenePhase
    @State private var files: [URL] = []
    @State private var current: DraftFile?
    @State private var busy = false
    @State private var importing = false
    @State private var creating = false
    @State private var newType = UTType.rtf
    @State private var name = ""
    @State private var message: String?

    private let directory = URL.documentsDirectory

    var body: some View {
        NavigationStack {
            if let current {
                OpenDraft(file: current)
                    .navigationTitle(current.fileURL.deletingPathExtension().lastPathComponent)
                    .navigationBarTitleDisplayMode(.inline)
                    .toolbar {
                        ToolbarItem(placement: .topBarLeading) {
                            Button("Documents", systemImage: "chevron.backward") {
                                Task { await close() }
                            }
                        }
                    }
            } else {
                List(files, id: \.self) { url in
                    Button {
                        Task { await open(url) }
                    } label: {
                        Label(url.lastPathComponent, systemImage: "doc.text")
                    }
                }
                .overlay {
                    if files.isEmpty {
                        ContentUnavailableView(
                            "No drafts yet", systemImage: "doc.text",
                            description: Text("Create a draft or open one from Files."))
                    }
                }
                .navigationTitle("BestEdit")
                .toolbar {
                    ToolbarItem(placement: .topBarLeading) {
                        Button("Open from Files", systemImage: "folder") { importing = true }
                    }
                    ToolbarItem(placement: .primaryAction) {
                        Menu("New document", systemImage: "square.and.pencil") {
                            Button("New Rich Text") { beginCreating(.rtf) }
                            Button("New Plain Text") { beginCreating(.plainText) }
                        }
                    }
                }
                .onAppear { refresh() }
                .refreshable { refresh() }
            }
        }
        .disabled(busy)
        .alert("New Document", isPresented: $creating) {
            TextField("Name", text: $name)
            Button("Cancel", role: .cancel) {}
            Button("Create") { Task { await create() } }
        }
        .alert(
            "Document Error",
            isPresented: Binding(
                get: { message != nil },
                set: { if !$0 { message = nil } })
        ) {
            Button("OK") {}
        } message: {
            Text(message ?? "")
        }
        .fileImporter(isPresented: $importing, allowedContentTypes: [.rtf, .plainText]) { result in
            switch result {
            case .success(let url): Task { await open(url) }
            case .failure(let error):
                if (error as? CocoaError)?.code != .userCancelled {
                    message = error.localizedDescription
                }
            }
        }
        .onOpenURL { url in Task { await open(url) } }
        .onChange(of: scenePhase) { _, phase in
            if phase == .active, current == nil { refresh() }
            if phase == .background, let current, current.hasUnsavedChanges {
                current.autosave { saved in
                    if !saved { message = "The latest changes couldn’t be saved." }
                }
            }
        }
    }

    private func refresh() {
        do {
            files = try FileManager.default.contentsOfDirectory(
                at: directory,
                includingPropertiesForKeys: [.isRegularFileKey, .contentTypeKey],
                options: [.skipsHiddenFiles]
            ).filter {
                guard
                    let values = try? $0.resourceValues(forKeys: [
                        .isRegularFileKey, .contentTypeKey
                    ]),
                    let type = values.contentType
                else { return false }
                return values.isRegularFile == true
                    && (type.conforms(to: .rtf) || type.conforms(to: .plainText))
            }.sorted {
                $0.lastPathComponent.localizedStandardCompare($1.lastPathComponent)
                    == .orderedAscending
            }
        } catch { message = error.localizedDescription }
    }

    private func beginCreating(_ type: UTType) {
        newType = type
        name = ""
        creating = true
    }

    private func create() async {
        let title = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !title.contains("/"), !title.hasPrefix(".") else {
            message = "Choose a name without a slash or a leading period."
            return
        }
        let ext = newType == .rtf ? "rtf" : "txt"
        let stem =
            (title as NSString).pathExtension.lowercased() == ext
            ? (title as NSString).deletingPathExtension : title
        let base = stem.isEmpty ? "Untitled" : stem
        do {
            let data = try WritingDocument(type: newType).encoded()
            var number = 1
            while true {
                let stem = number == 1 ? base : "\(base) \(number)"
                let url = directory.appendingPathComponent(stem).appendingPathExtension(ext)
                do {
                    try data.write(to: url, options: .withoutOverwriting)
                    refresh()
                    await open(url)
                    return
                } catch CocoaError.fileWriteFileExists where title.isEmpty {
                    number += 1
                }
            }
        } catch { message = error.localizedDescription }
    }

    private func open(_ url: URL) async {
        guard !busy, url != current?.fileURL else { return }
        busy = true
        defer { busy = false }
        do {
            let type = UTType(filenameExtension: url.pathExtension)
            guard let type, type.conforms(to: .rtf) || type.conforms(to: .plainText) else {
                message = "Choose a rich-text (.rtf) or plain-text document."
                return
            }
            let next = try DraftFile(url: url, type: type.conforms(to: .rtf) ? .rtf : .plainText)
            guard await next.open() else { throw CocoaError(.fileReadUnknown) }
            if let current, !(await current.close()) {
                await next.close()
                throw CocoaError(.fileWriteUnknown)
            }
            current = next
        } catch { message = error.localizedDescription }
    }

    private func close() async {
        guard !busy, let current else { return }
        busy = true
        defer { busy = false }
        if await current.close() {
            self.current = nil
        } else {
            message = "The document couldn’t be saved. Your draft is still open."
        }
    }
}

private struct OpenDraft: View {
    @ObservedObject var file: DraftFile
    @State private var state = UIDocument.State.normal

    var body: some View {
        EditorView(
            document: Binding(get: { file.draft }, set: file.edit),
            editable: !state.contains(.editingDisabled) && !state.contains(.inConflict)
        )
        .id(ObjectIdentifier(file))
        .onAppear { state = file.documentState }
        .onReceive(
            NotificationCenter.default.publisher(
                for: UIDocument.stateChangedNotification, object: file)
        ) {
            _ in state = file.documentState
        }
    }
}
