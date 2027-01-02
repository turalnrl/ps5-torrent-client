# PS5 Torrent Client

A PS5 homebrew torrent-client project with a portable BitTorrent protocol core, an Azerbaijani Liquid Glass web UI, and a desktop-development HTTP bridge to Transmission.

> **Development status:** early portable protocol-core implementation. This repository does not yet contain a working PS5 title package or a complete torrent client. The C core parses BitTorrent v1 single- and multi-file layouts, builds tracker announce URLs, parses compact IPv4 tracker responses, and implements peer-wire framing, round-robin peer request scheduling, connection retry/backoff, piece assembly, SHA-1 verification and verified storage callbacks. The native peer runtime and download-session controller now connect tracker-supplied peers to the peer socket adapter and secure storage callback; a host integration test downloads and verifies a complete single-file torrent through that path. POSIX PS5 socket and rooted filesystem adapters have host tests and SDK compile workflows. A local HTTP API and Azerbaijani web UI connect to an existing Transmission 4.1+ daemon for desktop development. The download session now drives tracker announce through an injected HTTP GET callback and adds compact IPv4 peers. A bounded libcurl HTTP(S) adapter is available for desktop builds; a TLS-capable PS5 HTTP callback, native-title packaging and firmware 14.42 runtime compatibility are still outstanding.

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
- Single-peer coordinator joining stream framing, peer state, scheduler, outbound request encoding and incoming piece callback dispatch
- Multi-peer request dispatch across caller-managed peer coordinators, with peer-owned block validation and CHOKE cleanup
- Optional Transmission 4.1+ JSON-RPC adapter for desktop development

The tracker HTTP and peer TCP modules define platform callback contracts. They do not themselves implement sockets, DNS, TLS, or PS5-specific networking. Platform callbacks must provide bounded I/O behavior; the portable peer exchange currently applies the timeout only to the connect callback.

### Single-peer coordinator

`ps5tc_peer_coordinator` operates on one already-handshaken peer. It consumes fragmented/coalesced peer-wire frames, skips unknown extension IDs, updates peer state, releases that peer's outstanding scheduler reservations on CHOKE, and sends one REQUEST at a time through an injected complete-send callback. Incoming PIECE blocks must match a request owned by that peer before they are passed to the application callback. `ps5tc_peer_group_request_next` snapshots a caller-supplied array of coordinators, applies rarest-first scheduling across their peer bitfields, and sends the selected REQUEST through the chosen peer. Set each coordinator's peer index to its array position and configure scheduler owner storage before initialization. The caller owns all coordinators, snapshots, callbacks and buffers. This is request dispatch only: it does not own sockets, discover peers, implement upload requests, run timeout/retry policy, or manage peer lifecycles.

## Not implemented yet

- Concrete HTTP/HTTPS and TCP socket adapters for the PS5 platform
- Tracker UDP announce
- Peer discovery/lifecycle management, timeout/retry policy and upload serving
- End-to-end multi-peer socket event loop and connection management
- Concrete filesystem adapter: directory creation, secure file opening, bounded positional writes, flush/sync and resume metadata
- Magnet metadata exchange (BEP 9)
- Full socket-driven torrent download lifecycle and disk I/O
- Full multi-file end-to-end transfer test on the PS5 target
- DHT (BEP 5), µTP, protocol encryption and BitTorrent v2

## PS5 build status

A standard desktop build is **not** a PS5 build. A PS5 target requires a compatible homebrew SDK/toolchain, platform libraries, packaging tools and runtime validation on the target firmware. Kstuff support alone does not prove native-title compatibility. Firmware 14.42 runtime compatibility remains unverified. See [the native feasibility assessment](docs/PS5_NATIVE_FEASIBILITY.md).

## Security notes

- The management server is intended for a trusted local network.
- Do not expose it directly to the public internet.
- The local HTTP API requires a bearer token when binding beyond localhost; keep it on a trusted LAN and use a long random token.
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
13. [x] Incremental peer-wire stream decoder and single-peer coordinator
14. [x] Multi-peer request dispatch and peer-owned block validation
15. [ ] Full multi-peer socket-driven download loop and concrete disk I/O
16. [ ] Concrete PS5 networking adapters and firmware 14.42 runtime validation
17. [x] Local HTTP management API and Azerbaijani responsive web UI (desktop/Transmission development bridge)\n18. [x] Native peer runtime and download-session orchestration with verified storage callback (host end-to-end single-file test)\n19. [ ] PS5 tracker HTTP transport, persistent state and resume recovery\n20. [ ] Native PS5 title packaging and firmware 14.42 runtime validation

## License

License to be selected before distributing binaries or incorporating third-party components.


### Piece block assembly

The portable core includes a caller-buffer-backed piece assembler. It accepts out-of-order fixed-size blocks (including a shorter final block), rejects duplicate or misaligned blocks, and verifies the complete piece against its expected SHA-1 digest. On hash mismatch it clears block tracking so the piece can be downloaded again. Piece hashes are exposed by the metainfo parser through an accessor; the original `.torrent` byte buffer must remain alive while the parsed metainfo object is used.

### Storage layout safety

The portable core validates torrent-relative paths (rejecting absolute paths, drive prefixes, empty/dot/dot-dot components, control characters and colon characters) and maps a torrent-global byte range to one or more file-relative spans. The write dispatcher can split a verified piece across files and invoke a platform positional-write callback. It does not itself create directories or open files. The callback MUST resolve paths beneath a trusted pre-opened root and prevent symlink/reparse-point escapes; the portable path validator alone is not a filesystem security boundary. A failed multi-file write may have partially modified earlier files.

### Storage write callback

`ps5tc_storage_write_range` dispatches a torrent-global byte range into file-relative positional writes, including pieces that cross file boundaries. The platform callback must guarantee complete writes and securely resolve each relative path beneath a trusted root (no symlink/reparse-point traversal). Return `-1` means validation or the first callback failed; `-2` means a later callback failed after earlier spans may have been written. The caller should retry the full verified piece or use a transactional strategy.

### Per-peer request ownership

The request scheduler can optionally use caller-owned `uint32_t` storage to record which peer owns each outstanding block request. `ps5tc_request_scheduler_release_peer` releases only that peer's outstanding requests after a disconnect or timeout; completed blocks belonging to other peers are unaffected. Configure owner storage before scheduling requests. Without owner storage, the caller must manage peer-specific cleanup itself.

### Incremental peer-wire stream

`ps5tc_peer_stream` buffers partial TCP reads and exposes complete length-prefixed peer-wire frames without assuming that one receive call equals one message. It handles split headers/bodies, multiple coalesced frames, keep-alives and unknown message IDs (which can be consumed/skipped). The caller supplies the frame buffer and must consume each ready frame before relying on its payload pointer after further buffer mutation. It is a framing utility and does not own a socket.
