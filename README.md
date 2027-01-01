# PS5 Torrent Client

A native homebrew torrent-client project for PS5, with an Azerbaijani-first management interface.

> **Development status:** early portable protocol-core implementation. This repository does not yet contain a working PS5 title package or a complete torrent client. The C core parses BitTorrent v1 metainfo and magnet URIs, builds tracker announce URLs, parses compact IPv4 tracker responses, provides a callback-based tracker HTTP contract, and builds/parses peer handshakes. A callback-based TCP peer-handshake exchange, peer-wire message codec, peer-session state handler, piece block assembler with SHA-1 verification, safe storage-path/range-mapping helpers, a callback-based multi-file write dispatcher, a rarest-first block request scheduler, a verified piece-to-storage pipeline, and an incremental peer-wire stream decoder are implemented. A concrete filesystem adapter, socket-driven peer-wire loop and complete torrent download remain unimplemented.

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
- Piece block assembly with duplicate/misaligned block rejection and SHA-1 verification
- Storage path validation against absolute paths and traversal, plus global torrent-range mapping across files
- Piece-range dispatch to a platform-supplied positional-write callback, including multi-file pieces
- Block acceptance only for outstanding requests, SHA-1 verification, and commit-after-verification through the storage callback
- Optional per-block peer ownership tracking and bulk release of outstanding requests when a peer disconnects
- Incremental peer-wire frame buffering for fragmented and coalesced TCP reads
- Optional Transmission 4.1+ JSON-RPC adapter for desktop development

The tracker HTTP and peer TCP modules define platform callback contracts. They do not themselves implement sockets, DNS, TLS, or PS5-specific networking. Platform callbacks must provide bounded I/O behavior; the portable peer exchange currently applies the timeout only to the connect callback.

## Not implemented yet

- Concrete HTTP/HTTPS and TCP socket adapters for the PS5 platform
- Tracker UDP announce
- Full peer-wire session loop over connected sockets and upload/download coordination
- Concrete filesystem adapter: directory creation, secure file opening, bounded positional writes, flush/sync and resume metadata
- Magnet metadata exchange (BEP 9)
- Full socket-driven request scheduling and peer-loop coordination
- Actual multi-file path creation and disk I/O (path validation and range mapping helpers exist, but no filesystem writer)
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
11. [x] Portable rarest-first block request scheduler
12. [x] Verified piece assembly and callback-based storage commit pipeline
13. [ ] Full socket-driven session loop and concrete disk I/O
14. [ ] Concrete PS5 networking adapters and firmware 14.42 runtime validation
15. [ ] Persistent state, local HTTP API and Azerbaijani UI

## License

License to be selected before distributing binaries or incorporating third-party components.


### Piece block assembly

The portable BitTorrent core now includes a caller-buffer-backed piece assembler. It accepts out-of-order fixed-size blocks (including a shorter final block), rejects duplicate or misaligned blocks, and verifies the complete piece against its expected SHA-1 digest. On hash mismatch it clears block tracking so the piece can be downloaded again. Piece hashes are exposed by the metainfo parser through an accessor; the original `.torrent` byte buffer must remain alive while the parsed metainfo object is used. This remains a protocol/core component: disk persistence, end-to-end request/peer-loop integration, peer choking policy, and a real socket-driven download loop are not yet implemented.


### Storage layout safety

The portable core validates torrent-relative paths (rejecting absolute paths, drive prefixes, empty/dot/dot-dot components, control characters and colon characters) and maps a torrent-global byte range to one or more file-relative spans. The write dispatcher can split a verified piece across files and invoke a platform positional-write callback. It does not itself create directories or open files. The callback MUST resolve paths beneath a trusted pre-opened root and prevent symlink/reparse-point escapes; the portable path validator alone is not a filesystem security boundary. A failed multi-file write may have partially modified earlier files. The caller must still use a trusted download root and filesystem APIs that prevent symlink/reparse-point escapes (for example, directory-handle-relative operations with no-follow semantics where available).


### Storage write callback

`ps5tc_storage_write_range` dispatches a torrent-global byte range into file-relative positional writes, including pieces that cross file boundaries. The platform callback must guarantee complete writes and securely resolve each relative path beneath a trusted root (no symlink/reparse-point traversal). Return `-1` means validation or the first callback failed; `-2` means a later callback failed after earlier spans may have been written. The caller should retry the full verified piece or use a transactional strategy.


### Per-peer request ownership

The request scheduler can optionally use caller-owned `uint32_t` storage to record which peer owns each outstanding block request. `ps5tc_request_scheduler_release_peer` releases only that peer's outstanding requests after a disconnect or timeout; completed blocks belonging to other peers are unaffected. Configure owner storage before scheduling requests. Without owner storage, the scheduler retains its original request/release behavior, but the caller must manage peer-specific cleanup itself.


### Incremental peer-wire stream

`ps5tc_peer_stream` buffers partial TCP reads and exposes complete length-prefixed peer-wire frames without assuming that one receive call equals one message. It handles split headers/bodies, multiple coalesced frames, keep-alives and unknown message IDs (which can be consumed/skipped). The caller supplies the frame buffer and must consume each ready frame before relying on its payload pointer after further buffer mutation. This is a framing utility only; it does not own a socket or run a peer session.
