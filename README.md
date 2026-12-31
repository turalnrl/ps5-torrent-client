# PS5 Torrent Client

A native homebrew torrent-client project for PS5, with an Azerbaijani-first management interface.

> **Development status:** early portable protocol-core implementation. This repository does not yet contain a working PS5 title package. The C core parses BitTorrent v1 metainfo and magnet URIs, builds tracker announce URLs, parses compact IPv4 tracker responses, exposes a callback-based HTTP transport contract, and serializes/parses the fixed BitTorrent v1 peer handshake. A platform-specific HTTP/socket adapter, peer-wire message exchange and piece transfer are not implemented yet.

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
- `src/bittorrent`: portable C BitTorrent protocol core
- `src/torrent`: existing portable torrent-manager abstraction and optional Transmission RPC adapter
- `platform/ps5`: C-only native-title feasibility probe
- `src/network`: local HTTP management API
- `src/storage`: settings and download-path handling
- `src/ui`: UI resources and localization
- `tests`: portable unit tests

The Transmission 4.1+ adapter connects to an already-running daemon; it is not the native PS5 engine. The new C core is designed to avoid a C++ runtime dependency in the first native porting stage.

## Portable development build

Requirements: CMake 3.20+ and a C/C++ compiler.

```sh
cmake -S . -B build -DPS5TC_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Current implementation

- C bencode parser for BitTorrent v1 metainfo
- Extracts single-file and multi-file torrent names and total lengths
- Reads piece length and piece-hash count
- Computes SHA-1 over the exact encoded `info` dictionary (the BitTorrent info-hash)
- Portable unit test target for metainfo parsing
- Optional Transmission 4.1+ JSON-RPC adapter for desktop development

## Not implemented yet

- Magnet URI parsing for hexadecimal and Base32 btih info-hash decoding
- Tracker HTTP/UDP announce
- Peer handshake and peer-wire protocol
- Magnet metadata exchange (BEP 9)
- Piece scheduling, SHA-1 piece verification and disk I/O
- DHT (BEP 5), µTP, encryption and BitTorrent v2

## PS5 build status

A standard desktop build is **not** a PS5 build. A PS5 target requires a compatible homebrew SDK/toolchain, platform libraries, packaging tools and runtime validation on the target firmware. Kstuff support alone does not prove native-title compatibility. See [the native feasibility assessment](docs/PS5_NATIVE_FEASIBILITY.md).

## Security notes

- The management server is intended for a trusted local network.
- Do not expose it directly to the public internet.
- Authentication, request validation and safe path handling are required before enabling remote management.
- Only download content you have the right to access and distribute.

## Roadmap

1. [x] Initial repository scaffold
2. [x] Torrent engine interface and lifecycle
3. [x] Portable Transmission RPC adapter (desktop development only)
4. [x] PS5 native SDK feasibility assessment and C entry probe
5. [x] BitTorrent v1 metainfo parser and info-hash
6. [ ] Magnet URI parser and base32 info-hash
7. [ ] Tracker announce and peer discovery
8. [ ] Peer-wire protocol and piece transfer
9. [ ] Persistent state, local HTTP API and Azerbaijani UI
10. [ ] Build and validate native title on firmware 14.42

## License

License to be selected before distributing binaries or incorporating third-party components.
