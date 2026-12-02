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
        let utf8 = Array(text.utf8)
        var normalized: [UInt8] = []
        var tokens: [CSLyricToken] = []
        utf8.withUnsafeBufferPointer { bytes in
            var cursor = 0
            var range = CSTextLine()
            while cs_next_text_line(bytes.baseAddress, bytes.count, &cursor, &range) {
                let raw = String(decoding: bytes[range.start..<(range.start + range.length)], as: UTF8.self)
                let line = raw.trimmingCharacters(in: .whitespaces)
                let heading = sectionName(line)
                let value = heading ?? line
                let kind = heading != nil ? CS_LYRIC_SECTION : (line.isEmpty ? CS_LYRIC_BLANK : CS_LYRIC_TEXT)
                let start = normalized.count
                normalized.append(contentsOf: value.utf8)
                tokens.append(CSLyricToken(start: start, length: normalized.count - start, kind: kind))
            }
        }

        var sections: [Section] = []
        let succeeded = withUnsafeMutablePointer(to: &sections) { result in
            normalized.withUnsafeBufferPointer { bytes in
                tokens.withUnsafeBufferPointer { input in
                    cs_build_lyrics(bytes.baseAddress, input.baseAddress, input.count, max(0, linesPerSlide), true, true,
                                    UnsafeMutableRawPointer(result), { context, section, name, nameCount, slide, slideCount in
                        let output = context!.assumingMemoryBound(to: [Section].self)
                        if section == output.pointee.count {
                            output.pointee.append(Section(name: LyricTextParser.decode(name, nameCount), slides: []))
                        }
                        output.pointee[section].slides.append(LyricTextParser.decode(slide, slideCount))
                    }, { lhs, lhsCount, rhs, rhsCount in
                        LyricTextParser.decode(lhs, lhsCount) == LyricTextParser.decode(rhs, rhsCount)
                    })
                }
            }
        }
        return succeeded ? sections : []
    }

    private static func decode(_ bytes: UnsafePointer<UInt8>?, _ count: Int) -> String {
        String(decoding: UnsafeBufferPointer(start: bytes, count: count), as: UTF8.self)
    }
}
