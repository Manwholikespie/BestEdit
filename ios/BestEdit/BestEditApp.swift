import SwiftUI

@main
struct BestEditApp: App {
    init() {
        WritingSession.shared.start()
    }

    var body: some Scene {
        WindowGroup { DraftLibrary() }
    }
}
