// swift-tools-version: 6.0
import PackageDescription

var products: [Product] = [
    .library(name: "CueScreensCore", targets: ["CueScreensCore"]),
]
var targets: [Target] = [
    .target(name: "CueScreensSlideCore"),
    .target(name: "CueScreensCore", dependencies: ["CueScreensSlideCore"]),
    .testTarget(name: "CueScreensCoreTests", dependencies: ["CueScreensCore"]),
]

#if os(macOS)
products += [
    .executable(name: "CueScreens", targets: ["CueScreens"]),
    .executable(name: "cuescreens-mcp", targets: ["CueScreensMCP"]),
]
targets += [
    // The Claude connector: a stdio MCP server that forwards to the app.
    .executableTarget(
        name: "CueScreensMCP",
        path: "Sources/CueScreensMCP",
        swiftSettings: [.swiftLanguageMode(.v5)]
    ),
    // Blackmagic DeckLink output. Compiles a real driver when the Desktop
    // Video SDK headers are in Vendor/DeckLinkSDK/include, a stub otherwise.
    .target(
        name: "DeckLinkBridge",
        path: "Sources/DeckLinkBridge",
        cxxSettings: [.headerSearchPath("../../Vendor/DeckLinkSDK/include")],
        linkerSettings: [.linkedFramework("CoreFoundation")]
    ),
    // NDI in and out, by loading the NDI runtime at run time (no SDK to build).
    .target(name: "NDIBridge", path: "Sources/NDIBridge"),
    .executableTarget(
        name: "CueScreens",
        dependencies: ["CueScreensCore", "DeckLinkBridge", "NDIBridge"],
        path: "Sources/CueScreens",
        swiftSettings: [.swiftLanguageMode(.v5)],
        linkerSettings: [
            .linkedFramework("CoreMIDI"),
            .linkedFramework("AVFoundation"),
            .linkedFramework("Network"),
        ]
    ),
]
#endif

let package = Package(
    name: "CueScreens",
    platforms: [.macOS(.v14)],
    products: products,
    targets: targets,
    cxxLanguageStandard: .cxx17
)
