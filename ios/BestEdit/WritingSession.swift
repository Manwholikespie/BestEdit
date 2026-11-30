import Combine
import SwiftUI

// The shared C timer runs on the main run loop. Its other entry points are
// called from the app lifecycle and main-actor editor controls.
@_cdecl("beUiTimerChanged")
func timerDidChange() {
    MainActor.assumeIsolated { WritingSession.shared.timerChanged() }
}

@_cdecl("beUiStatsChanged")
func statsDidChange() {
    MainActor.assumeIsolated { WritingSession.shared.statsDidChange.send() }
}

enum DraftTime {
    static func key(for url: URL) -> String {
        let info = try? url.resourceValues(forKeys: [.documentIdentifierKey, .volumeUUIDStringKey])
        if let identifier = info?.documentIdentifier, identifier != 0,
            let volume = info?.volumeUUIDString
        {
            return "DraftTime.\(volume).\(identifier)"
        }
        // Providers without persistent IDs can still track a document in place.
        let path = url.standardizedFileURL.path
        let local = URL.documentsDirectory.standardizedFileURL.path + "/"
        return "DraftTime." + (path.hasPrefix(local) ? String(path.dropFirst(local.count)) : path)
    }

    static func seconds(for key: String) -> Double { UserDefaults.standard.double(forKey: key) }
}

@MainActor
final class WritingSession: ObservableObject {
    static let shared = WritingSession()
    let statsDidChange = PassthroughSubject<Void, Never>()
    private(set) var statsAvailable = false
    private var timedFile: DraftFile?
    private var pendingSeconds = 0.0
    private var resignActive: AnyCancellable?

    func start() {
        do {
            let directory = try FileManager.default.url(
                for: .applicationSupportDirectory,
                in: .userDomainMask, appropriateFor: nil, create: true)
            statsAvailable = beStatsOpen(directory.appendingPathComponent("stats.db").path) == 0
        } catch {
            statsAvailable = false
        }
        // Flush before suspension or phone lock, even if the app is reactivated
        // before SwiftUI delivers a background layout update.
        resignActive = NotificationCenter.default.publisher(
            for: UIApplication.willResignActiveNotification
        )
        .sink { _ in beTimerShutdown() }
        beTimerSetElapsedObserver { elapsed in
            MainActor.assumeIsolated { WritingSession.shared.pendingSeconds += elapsed }
        }
        beTimerInit()
    }

    func timerChanged() {
        if pendingSeconds >= 10 || beTimerIsRunning() == 0 { flushDocumentTime() }
        objectWillChange.send()
    }

    private func flushDocumentTime() {
        if let key = timedFile?.timeKey, pendingSeconds > 0 {
            UserDefaults.standard.set(DraftTime.seconds(for: key) + pendingSeconds, forKey: key)
        }
        pendingSeconds = 0
    }

    func finish(_ file: DraftFile) {
        guard timedFile === file else { return }
        beTimerShutdown()
        flushDocumentTime()
        timedFile = nil
    }

    private func claim(_ file: DraftFile) {
        guard timedFile !== file else { return }
        let wasRunning = beTimerIsRunning() != 0
        if let timedFile { finish(timedFile) }
        timedFile = file
        // A manually started timer follows typing into another open window.
        if wasRunning { beTimerToggle() }
    }

    func toggleTimer(for file: DraftFile) {
        if beTimerIsRunning() == 0 { claim(file) }
        beTimerToggle()
    }

    func recordEdit(in file: DraftFile, wordDelta: Int64) {
        claim(file)
        if wordDelta != 0 {
            beStatsAddWords(max(wordDelta, 0), max(-wordDelta, 0))
            statsDidChange.send()
        }
        beTimerActivity()
    }

    var elapsed: String {
        var buffer = [CChar](repeating: 0, count: 32)
        beFmtClock(beTimerSession(), &buffer)
        return String(cString: buffer)
    }
}
