# PS5 Torrent Client

A PS5 homebrew torrent-client project with a portable BitTorrent protocol core, an Azerbaijani Liquid Glass web UI, and a desktop-development HTTP bridge to Transmission.

> **Development status:** a portable C download engine and a PS5 native download ELF are now built. The runner reads a BitTorrent v1 .torrent file from `/data/ps5tc/input.torrent`, opens an inbound IPv4 listener on TCP 6881, announces through a plain-HTTP tracker, downloads pieces, verifies SHA-1 and writes beneath `/data/ps5tc/downloads`. Host CI covers outbound/inbound peer handling, single-/multi-file storage, tracker parsing and HTTP transport. The Azerbaijani Liquid Glass web UI and local HTTP management API are available in the desktop/Transmission development mode. This is not yet a signed PKG or a verified firmware 14.42 release: HTTPS-only PS5 trackers, magnet metadata exchange, DHT/PEX, upload/seeding, resume persistence and native web-UI integration remain outstanding.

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
- `src/bittorrent`: portable C BitTorrent protocol core, peer runtime and download-session controller
- `src/torrent`: torrent-manager abstraction and optional Transmission RPC adapter
- `platform/ps5`: C-only POSIX peer/listener, rooted storage and plain-HTTP tracker adapters; native download runner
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
- Multi-peer lifecycle runtime with inbound listener, handshake validation, bounded connect/accept work and retry/backoff\n- Download-session controller with tracker announces, lazy piece buffers, SHA-1 verification, verified storage commit and byte counters\n- POSIX PS5 plain-HTTP tracker GET adapter; optional bounded libcurl HTTP(S) desktop adapter\n- Optional Transmission 4.1+ JSON-RPC adapter for desktop development

The portable tracker and peer modules define callback contracts. The PS5 platform layer implements IPv4 TCP connect/listen/accept and a bounded plain-HTTP tracker GET; the optional desktop libcurl adapter supports HTTP(S) with certificate verification. The PS5 tracker adapter does not implement TLS or redirects. Peer handshakes use bounded socket timeouts and established peer-wire reads are nonblocking so the runtime pump can service multiple peers.

### Single-peer coordinator

`ps5tc_peer_coordinator` operates on one already-handshaken peer. It consumes fragmented/coalesced peer-wire frames, skips unknown extension IDs, updates peer state, releases that peer's outstanding scheduler reservations on CHOKE, and sends one REQUEST at a time through an injected complete-send callback. Incoming PIECE blocks must match a request owned by that peer before they are passed to the application callback. `ps5tc_peer_group_request_next` snapshots a caller-supplied array of coordinators, applies rarest-first scheduling across their peer bitfields, and sends the selected REQUEST through the chosen peer. Set each coordinator's peer index to its array position and configure scheduler owner storage before initialization. The caller owns all coordinators, snapshots, callbacks and buffers. The coordinator itself does not own sockets or implement upload requests; the higher-level peer runtime owns outbound/inbound connection lifecycles, bounded connect/accept work and retry/backoff.

## Not implemented yet

- HTTPS/TLS tracker transport on PS5 and tracker UDP
- Magnet metadata exchange (BEP 9), DHT (BEP 5), peer exchange and µTP
- Upload/seeding and complete peer request serving
- Persistent settings, resume metadata and crash-safe recovery (existing files are rehashed on startup when a read callback is provided)
- Native web-management API/UI integration; the current web UI controls the desktop Transmission bridge
- Firmware 14.42 execution and sustained real-console download validation
- Signed native-title folder/PKG packaging

## Desktop HTTP UI

The Azerbaijani Liquid Glass UI is served by the desktop HTTP API and controls a
Transmission 4.1+ daemon. Build with the optional RPC and tracker transports:

```sh
cmake -S . -B build -DPS5TC_WITH_TRANSMISSION_RPC=ON -DPS5TC_WITH_CURL_TRACKER=ON
cmake --build build
```

Set `PS5TC_RPC_URL` (default `http://127.0.0.1:9091/transmission/rpc`),
then run `build/ps5-torrent-client`. The default HTTP bind is
`127.0.0.1:8080`. To access it from another device on the LAN, set
`PS5TC_HTTP_BIND=0.0.0.0` and a random `PS5TC_HTTP_TOKEN` of at least 32 characters; the server refuses
non-loopback binds without a sufficiently long token. Open
`http://<computer-ip>:8080/src/ui/` and enter the same token in the UI's API
token field. Keep the token private. The built-in HTTP server does not provide TLS; use it only on a trusted LAN or place it behind a TLS-terminating reverse proxy.

## PS5 build status

A pinned PS5 payload SDK workflow now builds both an adapter smoke-test ELF and a native download ELF. The native runner requires a .torrent file at /data/ps5tc/input.torrent and supports plain HTTP trackers only. These ELFs are not a signed native-title folder or PKG. Firmware 14.42 execution, storage behavior under sustained downloads and native-title compatibility still require real-console validation. See [the native feasibility assessment](docs/PS5_NATIVE_FEASIBILITY.md). For console-side test steps, see [the firmware 14.42 validation checklist](docs/PS5_14_42_VALIDATION.md).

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
17. [x] Local HTTP management API and Azerbaijani responsive web UI (desktop/Transmission development bridge)\n18. [x] Native peer runtime and download-session orchestration with verified storage callback (host end-to-end single-file test)\n19. [ ] PS5 HTTPS/TLS tracker transport, persistent state and resume recovery\n20. [ ] Native PS5 title packaging and firmware 14.42 runtime validation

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
