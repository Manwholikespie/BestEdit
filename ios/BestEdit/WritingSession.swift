import Combine
import SwiftUI

// The shared C timer runs on the main run loop. Its other entry points are
// called from the app lifecycle and main-actor editor controls.
@_cdecl("beUiTimerChanged")
func timerDidChange() {
    MainActor.assumeIsolated { WritingSession.shared.objectWillChange.send() }
}

@_cdecl("beUiStatsChanged")
func statsDidChange() {
    MainActor.assumeIsolated { WritingSession.shared.statsDidChange.send() }
}

@MainActor
final class WritingSession: ObservableObject {
    static let shared = WritingSession()
    let statsDidChange = PassthroughSubject<Void, Never>()
    private(set) var statsAvailable = false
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
        beTimerInit()
    }

    func recordEdit(wordDelta: Int64) {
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
