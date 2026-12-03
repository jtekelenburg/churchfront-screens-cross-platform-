import Foundation

enum PresentationFile {
    static func encoder() -> JSONEncoder {
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        encoder.dateEncodingStrategy = .iso8601
        return encoder
    }

    static func windowsSafeName(_ filename: String) -> String {
        let invalid = CharacterSet(charactersIn: #"<>:"/\|?*"#)
        let name = filename.components(separatedBy: invalid).joined(separator: "-")
        let stem = name.prefix { $0 != "." }.uppercased()
        let devices = ["CON", "PRN", "AUX", "NUL"] + (1...9).flatMap { ["COM\($0)", "LPT\($0)"] }
        return devices.contains(stem) ? "_\(name)" : name
    }

    static func write(_ presentation: Presentation, to url: URL) throws {
        try encoder().encode(presentation).write(to: url, options: .atomic)
    }

    static func writeWindowsCopy(_ presentation: Presentation, to url: URL) throws {
        var copy = WindowsCopy(name: presentation.name + " (Windows)")
        var previousGroup: Int?
        for item in presentation.ordered() where item.slide.enabled {
            if item.groupIndex != previousGroup {
                copy.groups.append(WindowsCopy.Group(name: item.group.name, color: item.group.color))
                previousGroup = item.groupIndex
            }
            copy.groups[copy.groups.count - 1].slides.append(
                WindowsCopy.Slide(label: item.slide.label, elements: [.init(text: item.slide.plainText)])
            )
        }
        guard !copy.groups.isEmpty else { throw ExportError.noEnabledSlides }
        try encoder().encode(copy).write(to: url, options: .atomic)
    }

    private struct WindowsCopy: Encodable {
        struct Group: Encodable {
            var id = UUID()
            let name: String
            let color: RGBA
            var slides: [Slide] = []
        }

        struct Slide: Encodable {
            struct Element: Encodable {
                var id = UUID()
                var kind = "text"
                let text: String
            }
            var id = UUID()
            let label: String
            let elements: [Element]
        }

        var id = UUID()
        let name: String
        var kind = "song"
        var groups: [Group] = []
    }

    private enum ExportError: LocalizedError {
        case noEnabledSlides

        var errorDescription: String? { "The presentation has no enabled slides to export." }
    }

}
