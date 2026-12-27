# Song provider foundation

The shared C++ song provider is an independent contract for authorized song content. The initial LocalProvider accepts only caller-supplied lyrics after an explicit permission confirmation, supports title, author and exact song-number searches, and returns metadata separately from lyric contents. It does not connect to CCLI or any other service. The in-memory implementation is deliberately not persistent and is not yet wired to the Windows or Linux operator UI. macOS's existing TextImport remains unchanged.

A future approved SongSelect provider may implement the same interface after CCLI supplies partner authorization and documented API specifications. Do not implement or call undocumented endpoints, copy another application's credentials, or treat login as permission to retrieve all songs. The public CCLI reporting program is described at https://ccli.com/ca/en/auto-reporting; the official program is not implemented here. The next milestones are file-import and UI integration, copyright metadata persistence and a local usage ledger, followed by an authorized live provider when available.

The test uses synthetic text only. The C++17 header is independent of network libraries and can compile on desktop platforms. ASCII case folding is intentionally limited; Unicode-aware search and durable storage are future work.
