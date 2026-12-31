# PS5 Torrent Client

A native homebrew torrent-client project for PS5, with an Azerbaijani-first management interface.

> **Development status:** early portable protocol-core implementation. This repository does not yet contain a working PS5 title package or a complete torrent client. The C core parses BitTorrent v1 metainfo and magnet URIs, builds tracker announce URLs, parses compact IPv4 tracker responses, provides a callback-based tracker HTTP contract, and builds/parses peer handshakes. A callback-based TCP peer-handshake exchange and a peer-wire message codec for control, HAVE, BITFIELD, REQUEST, PIECE and CANCEL frames, and a peer-session state handler for choke/interest state, piece availability and incoming request/piece events are implemented. Concrete PS5 networking, peer-wire session handling, piece transfer and storage are not implemented.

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
- `src/torrent`: torrent-manager abstraction and optional Transmission RPC adapter
- `platform/ps5`: C-only native-title feasibility probe
- `src/network`: planned local HTTP management API
- `src/storage`: planned settings and download-path handling
- `src/ui`: planned UI resources and localization
- `tests`: portable unit tests

The Transmission 4.1+ adapter connects to an already-running daemon; it is not the native PS5 engine. The C protocol core is designed to avoid a C++ runtime dependency in the first native porting stage.

## Portable development build

Requirements: CMake 3.20+ and a C/C++ compiler.

```sh
cmake -S . -B build -DPS5TC_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Implemented protocol foundations

- C bencode parser for BitTorrent v1 metainfo
- Single-file and multi-file torrent name/length extraction
- Piece length and piece-hash count parsing
- SHA-1 over the exact encoded `info` dictionary (the BitTorrent v1 info-hash)
- Magnet URI parsing for hexadecimal and Base32 `btih` hashes, plus display-name decoding
- Tracker announce URL construction with percent-encoded binary info-hash and peer ID
- Bencoded tracker response parsing, including compact IPv4 peer lists
- Callback-based HTTP announce adapter with response-size and HTTP-status checks
- BitTorrent v1 68-byte peer-handshake serialization and validation
- Callback-based TCP peer-handshake exchange with partial-send/partial-receive handling and guaranteed socket close after successful connect
- Peer-wire frame parser for keep-alive, control, HAVE, BITFIELD, REQUEST, PIECE and CANCEL messages
- Encoders for control, HAVE, REQUEST and CANCEL messages, with request block-length validation
- Peer-session state tracking for choke/interest flags, MSB-first piece bitmaps, HAVE/BITFIELD updates and request/cancel/piece events
- Optional Transmission 4.1+ JSON-RPC adapter for desktop development

The tracker HTTP and peer TCP modules define platform callback contracts. They do not themselves implement sockets, DNS, TLS, or PS5-specific networking. Platform callbacks must provide bounded I/O behavior; the portable peer exchange currently applies the timeout only to the connect callback.

## Not implemented yet

- Concrete HTTP/HTTPS and TCP socket adapters for the PS5 platform
- Tracker UDP announce
- Full peer-wire session loop over connected sockets, request scheduling and upload/download coordination
- Magnet metadata exchange (BEP 9)
- Peer scheduling, piece selection and SHA-1 piece verification
- Safe multi-file path creation and disk I/O
- DHT (BEP 5), µTP, protocol encryption and BitTorrent v2

## PS5 build status

A standard desktop build is **not** a PS5 build. A PS5 target requires a compatible homebrew SDK/toolchain, platform libraries, packaging tools and runtime validation on the target firmware. Kstuff support alone does not prove native-title compatibility. Firmware 14.42 runtime compatibility remains unverified. See [the native feasibility assessment](docs/PS5_NATIVE_FEASIBILITY.md).

## Security notes

- The management server is intended for a trusted local network.
- Do not expose it directly to the public internet.
- Authentication, request validation and safe path handling are required before enabling remote management.
- Validate and sanitize torrent-provided file paths before writing files.
- Only download content you have the right to access and distribute.

## Roadmap

1. [x] Initial repository scaffold
2. [x] Torrent engine interface and lifecycle
3. [x] Portable Transmission RPC adapter (desktop development only)
4. [x] PS5 native SDK feasibility assessment and C entry probe
5. [x] BitTorrent v1 metainfo parser and info-hash
6. [x] Magnet URI parser and Base32 btih decoding
7. [x] Tracker HTTP announce URL/response foundations and callback contract
8. [x] Peer handshake framing and callback-based TCP handshake exchange
9. [x] Peer-wire message frame parsing and common message encoders
10. [x] Peer-session state and incoming message event handling
11. [ ] Full socket-driven session loop, piece scheduling, verification and disk I/O
12. [ ] Concrete PS5 networking adapters and firmware 14.42 runtime validation
13. [ ] Persistent state, local HTTP API and Azerbaijani UI

## License

License to be selected before distributing binaries or incorporating third-party components.


### Piece block assembly

The portable BitTorrent core now includes a caller-buffer-backed piece assembler. It accepts out-of-order fixed-size blocks (including a shorter final block), rejects duplicate or misaligned blocks, and verifies the complete piece against its expected SHA-1 digest. On hash mismatch it clears block tracking so the piece can be downloaded again. Piece hashes are exposed by the metainfo parser through an accessor; the original `.torrent` byte buffer must remain alive while the parsed metainfo object is used. This remains a protocol/core component: disk persistence, request scheduling, peer choking policy, and a real socket-driven download loop are not yet implemented.
