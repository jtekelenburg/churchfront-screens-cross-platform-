# Desktop platform feature parity

Reference: macOS application on main. Preserve existing native macOS behavior and the cross-platform branch. Windows WinUI 3 and Linux Qt 6 are native frontends; shared C++ interfaces should not require rewriting working Swift code.

Status labels: existing, partial, planned, verified. A feature is verified only after platform build and behavioral tests pass. The following is a backlog, not a claim of implementation.

| Feature | Windows | Linux | Acceptance |
|---|---|---|---|
| Service order, songs, arrangements, notes | Partial | Planned | Load reference fixtures, identical order and enabled slides |
| Rich slide rendering | Partial | Planned | Compare reference text, shapes, images, media, transforms and layer order |
| Show/Edit/Stream/Setup | Partial | Planned | Equivalent operator workflows and persistence |
| Library, themes, chord charts, KJV | Planned | Planned | Round-trip reference library without losing fields |
| Screen looks, layers, canvases | Planned | Planned | Independent audience, stage and stream outputs |
| Stage clocks, timers, notes | Planned | Planned | Current/next and timer state agree |
| Media, audio, transitions | Planned | Planned | Playback, seeking, looping, transitions and sync |
| DeckLink fill/key, NDI | Planned | Planned | SDK-enabled hardware tests, graceful SDK absence |
| Stream encoder | Planned | Planned | Local test receiver and A/V sync |
| MIDI, guide track, vocal follow | Planned | Planned | Recorded fixture and simulated input tests |
| Imports | Planned | Planned | ProPresenter 6/7, Keynote, SongSelect, ChordPro, OpenLyrics, Planning Center, plain text |
| Control | Planned | Planned | RossTalk, TCP, UDP, OSC, HTTP, web remote and documented presentation API |
| Follow ProPresenter | Planned | Planned | Read-only fixture server |
| MCP connector | Planned | Planned | Local transport, undo and operator approval tests |
| Output watchdog | Planned | Planned | Operator failure does not interrupt live output |

## Delivery gates
1. Establish Linux Qt 6 desktop baseline and CI on AMD64; ARM64 build when runner available.
2. Shared model and fixture compatibility, including unknown JSON preservation.
3. Cross-platform compositor and thumbnails; compare reference output with documented font and pixel tolerances.
4. Independent output processes, stage displays, looks and canvases.
5. Media, audio, streaming and professional I/O.
6. Imports, remote control, automation and connector.
7. Package and regression-test Windows, macOS and Linux. Do not label parity complete until all applicable gates pass.

Edge blending is deferred separately; preserve existing implementation and tests. Vendor SDK and hardware availability may block hardware validation. Keep network control opt-in and preserve approval requirements.
