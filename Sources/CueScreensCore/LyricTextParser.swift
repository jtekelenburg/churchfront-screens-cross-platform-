import Foundation
import CueScreensSlideCore

/// Turns pasted lyrics into groups and slides.
///
///     [Verse 1]            a line in brackets, or a line that is only a
///     Amazing grace...     known section name ("Chorus", "Verse 2:"),
///                          starts a group
///     (blank line)         starts a new slide in the same group
///
/// `linesPerSlide` splits long stanzas (0 keeps each stanza whole).
public enum LyricTextParser {
    public struct Section: Equatable {
        public let name: String
        public fileprivate(set) var slides: [String]
    }

    private static let sectionWords = ["verse", "chorus", "pre-chorus", "prechorus", "pre chorus", "bridge", "tag",
                               "intro", "outro", "ending", "interlude", "instrumental", "vamp", "refrain",
                               "turnaround", "title", "hook"]

    public static func sectionName(_ line: String) -> String? {
        var t = line.trimmingCharacters(in: .whitespaces)
        if t.hasPrefix("[") && t.hasSuffix("]") { return String(t.dropFirst().dropLast()).trimmingCharacters(in: .whitespaces) }
        if t.hasSuffix(":") { t.removeLast() }
        let lower = t.lowercased()
        for w in sectionWords where lower == w || lower.hasPrefix(w + " ") {
            let rest = lower.dropFirst(w.count).trimmingCharacters(in: .whitespaces)
            if rest.isEmpty || rest.allSatisfy({ $0.isNumber || $0 == "x" || $0 == " " }) {
                return t.capitalized
            }
        }
        return nil
    }

    public static func parse(_ text: String, linesPerSlide: Int = 0) -> [Section] {
        var groups: [Section] = []
        var current: Section? = nil
        var stanza: [String] = []

        func flushStanza() {
            guard !stanza.isEmpty else { return }
            if current == nil {
                current = Section(name: "Verse 1", slides: [])
            }
            let chunks: [[String]]
            if linesPerSlide > 0 {
                chunks = stride(from: 0, to: stanza.count, by: linesPerSlide).map {
                    Array(stanza[$0..<min($0 + linesPerSlide, stanza.count)])
                }
            } else {
                chunks = [stanza]
            }
            current?.slides.append(contentsOf: chunks.map { $0.joined(separator: "\n") })
            stanza = []
        }
        func flushGroup() {
            flushStanza()
            if let g = current, !g.slides.isEmpty { groups.append(g) }
            current = nil
        }

        let utf8 = Array(text.utf8)
        utf8.withUnsafeBufferPointer { bytes in
            var cursor = 0
            var range = CSTextLine()
            while cs_next_text_line(bytes.baseAddress, bytes.count, &cursor, &range) {
                let raw = String(decoding: bytes[range.start..<(range.start + range.length)], as: UTF8.self)
                let line = raw.trimmingCharacters(in: .whitespaces)
                if let name = sectionName(line) {
                    flushGroup()
                    current = Section(name: name, slides: [])
                } else if line.isEmpty {
                    flushStanza()
                } else {
                    stanza.append(line)
                }
            }
        }
        flushGroup()

        // Match a repeated section against the first section with that name.
        var merged: [Section] = []
        for group in groups {
            if merged.first(where: { $0.name == group.name }) != group {
                merged.append(group)
            }
        }
        return merged
    }
}
