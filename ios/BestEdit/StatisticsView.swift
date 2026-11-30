import SwiftUI

private struct WritingReport {
    struct Entry: Identifiable {
        let id: String
        let words: Int64
        let seconds: Int64
    }

    let added: Int64
    let deleted: Int64
    let seconds: Int64
    let days: [Entry]

    init(period: Int32) {
        var report = StatsReport()
        beStatsReport(period, &report)
        added = report.nAdded
        deleted = report.nDeleted
        seconds = report.nSec
        let count = Int(report.nBucket)
        days = withUnsafeBytes(of: &report.a) { bytes in
            bytes.bindMemory(to: StatsBucket.self).prefix(count).reversed().map { bucket in
                let label = withUnsafeBytes(of: bucket.zLong) {
                    String(bytes: $0.prefix(while: { $0 != 0 }), encoding: .utf8) ?? ""
                }
                return Entry(id: label, words: bucket.nWord, seconds: bucket.nSec)
            }
        }
    }
}

struct StatisticsView: View {
    @Environment(\.dismiss) private var dismiss
    @State private var period = BE_WEEK
    @State private var report = WritingReport(period: BE_WEEK)

    var body: some View {
        NavigationStack {
            List {
                if WritingSession.shared.statsAvailable {
                    Picker("Period", selection: $period) {
                        Text("Week").tag(BE_WEEK)
                        Text("Month").tag(BE_MONTH)
                        Text("Year").tag(BE_YEAR)
                    }
                    .pickerStyle(.segmented)

                    Section("Totals") {
                        LabeledContent(
                            "Net words", value: (report.added - report.deleted).formatted())
                        LabeledContent("Words added", value: report.added.formatted())
                        LabeledContent("Words deleted", value: report.deleted.formatted())
                        LabeledContent("Writing time", value: duration(report.seconds))
                    }
                    Section(period == BE_YEAR ? "By month" : "By day") {
                        ForEach(report.days) { entry in
                            LabeledContent(entry.id) {
                                Text(
                                    "\(entry.words.formatted()) words · \(duration(entry.seconds))")
                            }
                        }
                    }
                } else {
                    Text("Writing statistics couldn’t be opened on this device.")
                }
            }
            .navigationTitle("Writing Statistics")
            .navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .confirmationAction) {
                    Button("Done") { dismiss() }
                }
            }
            .onChange(of: period, initial: true) { _, new in report = WritingReport(period: new) }
            .onReceive(WritingSession.shared.statsDidChange) {
                report = WritingReport(period: period)
            }
        }
    }

    private func duration(_ seconds: Int64) -> String {
        var buffer = [CChar](repeating: 0, count: 32)
        beFmtDuration(seconds, &buffer)
        return String(cString: buffer)
    }
}
