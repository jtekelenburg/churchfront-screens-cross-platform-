#if DEBUG
import Foundation

/// Loads a file produced by the native Windows app using the Mac library loader.
@MainActor
enum WindowsExportSelfTest {
    static func runIfAsked() {
        guard let path = ProcessInfo.processInfo.environment["CUESCREENS_WINDOWS_EXPORT_TEST"] else { return }
        do {
            try check(URL(fileURLWithPath: path))
            print("Windows presentation loaded with its ID, section order, and Unicode slide text.")
            exit(EXIT_SUCCESS)
        } catch {
            FileHandle.standardError.write(Data("Windows export test failed: \(error.localizedDescription)\n".utf8))
            exit(EXIT_FAILURE)
        }
    }

    private static func check(_ source: URL) throws {
        let fm = FileManager.default
        let root = fm.temporaryDirectory.appendingPathComponent("cuescreens-windows-export-\(UUID())")
        let presentations = root.appendingPathComponent("Presentations")
        try fm.createDirectory(at: presentations, withIntermediateDirectories: true)
        defer { try? fm.removeItem(at: root) }
        try fm.copyItem(at: source, to: presentations.appendingPathComponent(source.lastPathComponent))

        let imported = try TextImport.any(url: source)
        guard imported.ordered().map(\.slide.plainText) == ["Café 🎵", "Encore again"] else {
            throw Failure("The Import command did not preserve the Windows slide text.")
        }

        let document = try JSONSerialization.jsonObject(with: Data(contentsOf: source)) as? [String: Any]
        let exportedID = (document?["id"] as? String).flatMap(UUID.init(uuidString:))
        let library = Store(root: root)
        guard let exportedID, imported.id == exportedID, let presentation = library.presentation(exportedID) else {
            throw Failure("The library could not find the exported presentation by ID.")
        }
        let slides = presentation.ordered()
        guard slides.map(\.group.name) == ["Verse", "Chorus"],
              slides.map(\.slide.plainText) == ["Café 🎵", "Encore again"] else {
            throw Failure("The library did not preserve section order and slide text.")
        }
        guard PresentationFile.windowsSafeName("CON.json") == "_CON.json",
              PresentationFile.windowsSafeName("Songs? Sunday.json") == "Songs- Sunday.json" else {
            throw Failure("The export name was not safe to copy to Windows.")
        }
        let exportedAgain = root.appendingPathComponent("mac-export.json")
        try PresentationFile.write(presentation, to: exportedAgain)
        let reopened = try TextImport.any(url: exportedAgain)
        guard reopened.id == exportedID,
              reopened.groups.map(\.id) == presentation.groups.map(\.id),
              reopened.ordered().map(\.slide.id) == slides.map(\.slide.id),
              reopened.ordered().map(\.slide.plainText) == slides.map(\.slide.plainText) else {
            throw Failure("Re-exporting from the Mac did not preserve presentation identity and slide content.")
        }
        let windowsCopyURL = root.appendingPathComponent("windows-editable.json")
        var arranged = presentation
        let verse = arranged.groups[0].id
        let chorus = arranged.groups[1].id
        let arrangement = Arrangement(name: "Repeat", groupIDs: [chorus, verse, chorus])
        arranged.arrangements = [arrangement]
        arranged.arrangementID = arrangement.id
        arranged.groups[0].slides.append(Slide.text("Disabled"))
        arranged.groups[0].slides[arranged.groups[0].slides.count - 1].enabled = false
        try PresentationFile.writeWindowsCopy(arranged, to: windowsCopyURL)
        let editable = try TextImport.any(url: windowsCopyURL)
        let editableSlides = editable.ordered()
        guard editable.id != exportedID,
              Set(editableSlides.map(\.slide.id)).count == 3,
              editableSlides.map(\.group.name) == ["Chorus", "Verse", "Chorus"],
              editableSlides.map(\.slide.plainText) == ["Encore again", "Café 🎵", "Encore again"] else {
            throw Failure("The editable Windows copy did not preserve enabled slides in arrangement order.")
        }
    }

    private struct Failure: LocalizedError {
        let message: String
        init(_ message: String) { self.message = message }
        var errorDescription: String? { message }
    }
}
#endif
