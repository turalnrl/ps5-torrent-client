# PS5 Torrent Client

A native homebrew torrent-client project for PS5, with an Azerbaijani-first management interface.

> **Development status:** initial scaffold. This repository does not yet contain a working PS5 PKG. Native PS5 compilation and runtime compatibility must be verified against the target console firmware and an appropriate PS5 homebrew SDK/toolchain.

## Planned features

- Add torrents from `.torrent` files and magnet links
- Multiple simultaneous downloads
- List, progress, download/upload speed and peer information
- Pause, resume and remove tasks
- Select download location
- Azerbaijani interface
- HTTP-based management UI for a phone or computer on the local network
- Persistent settings and download state

## Architecture

- `src/app`: application entry point and lifecycle
- `src/torrent`: portable torrent-engine abstraction and Transmission RPC adapter
- `platform/ps5`: C-only native-title feasibility probe
- `src/network`: local HTTP management API
- `src/storage`: settings and download-path handling
- `src/ui`: UI resources and localization
- `tests`: portable unit tests

Transmission 4.1+ currently exists as an optional portable RPC client/adapter that connects to an already-running daemon; it is not built or embedded for PS5. See [the PS5 native feasibility assessment](docs/PS5_NATIVE_FEASIBILITY.md) before treating any code as console-ready.

## Portable development build

Requirements: CMake 3.20+ and a C++17 compiler.

```sh
cmake -S . -B build -DPS5TC_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Current implementation

- Transmission 4.1+ JSON-RPC 2.0 HTTP client (optional CMake feature)
- HTTP 409 session-ID challenge and retry
- Magnet link submission
- Local .torrent metadata upload through base64 metainfo
- Torrent listing, start, stop and remove operations
- Adapter mapping Transmission status, progress, byte counts and transfer rates to the app model

See [Transmission RPC setup](docs/TRANSMISSION_RPC.md).

## PS5 build status

A standard desktop build is **not** a PS5 build. A PS5 target requires a compatible homebrew SDK/toolchain, platform libraries, packaging tools and runtime validation on the target firmware. No compatibility claim is made for firmware 14.42 until tested.

## Security notes

- The management server is intended for a trusted local network.
- Do not expose it directly to the public internet.
- Authentication, request validation and safe path handling are required before enabling remote management.
- Only download content you have the right to access and distribute.

## Roadmap

1. [x] Initial repository scaffold
2. [x] Torrent engine interface and lifecycle
3. [x] Portable Transmission 4.1+ RPC adapter
4. [x] PS5 native SDK feasibility assessment and C entry probe
5. [ ] Build and launch minimal native title on firmware 14.42
6. [ ] Select/port a PS5-compatible torrent engine
7. [ ] Local HTTP API and Azerbaijani management UI
8. [ ] Persistent storage, title-folder packaging and runtime tests

## License

License to be selected before distributing binaries or incorporating third-party components.