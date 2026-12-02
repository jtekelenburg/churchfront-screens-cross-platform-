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
}
