import Observation
import SwiftUI

@Observable
final class PresentationExportOptions {
    enum Format: Hashable {
        case original
        case windowsText
    }

    var format: Format = .original
    let enabledSlideCount: Int

    init(presentation: Presentation) {
        enabledSlideCount = presentation.ordered().reduce(0) { count, item in
            count + (item.slide.enabled ? 1 : 0)
        }
    }
}

struct PresentationExportOptionsView: View {
    @Bindable var options: PresentationExportOptions

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Picker("Format", selection: $options.format) {
                Text("Original presentation").tag(PresentationExportOptions.Format.original)
                if options.enabledSlideCount > 0 {
                    Text("Editable Windows text copy").tag(PresentationExportOptions.Format.windowsText)
                }
            }
            .pickerStyle(.radioGroup)

            if options.enabledSlideCount == 0 {
                Text("Enable a slide to export an editable Windows copy.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            } else if options.format == .windowsText {
                Text(options.enabledSlideCount == 1
                     ? "Exports one enabled slide as editable text."
                     : "Exports \(options.enabledSlideCount) enabled slides in playback order as editable text.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            } else {
                Text("Keeps the presentation’s IDs, layout, and settings.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }
        }
        .frame(width: 340, alignment: .leading)
        .padding(12)
    }
}
