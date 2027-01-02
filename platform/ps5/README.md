# PS5 native-title probe

This folder contains the smallest C entry point used to validate the candidate
ps5link native-title toolchain.

## Why C first?

The candidate [ps5link-sdk](https://github.com/Rufidj/ps5link-sdk) documents
native C title examples and states that C++ is untested. The separate
[PS5Dev/PS5SDK](https://github.com/PS5Dev/PS5SDK) project is primarily a payload
SDK and says it does not currently build full applications or support C++ STL.

The application should not link the existing C++ torrent code into a PS5 target
until a supported C++ runtime and all required libraries are proven.

## Required external tools

- ps5-payload-sdk, providing `prospero-clang`
- ps5link-sdk, providing `linker/link_real` and `linker/crt1_ps5.o`
- SharpProspero, providing the ELF signing utility
- A firmware-matched, legitimately sourced and signed `sce_module/libc.prx`
- ShadowMountPlus on the target console

Do not copy proprietary Sony modules into this repository or redistribute them.

## BitTorrent peer TCP adapter

`peer_socket_posix.c` implements the portable peer transport callback contract
using the BSD/POSIX IPv4 socket API exposed by the candidate PS5 payload SDK.

- IPv4 numeric-address connections use a bounded nonblocking connect followed
  by a blocking socket for handshake and send operations.
- The initial BitTorrent handshake read and sends use the caller-provided I/O
  timeout.
- After the fixed-size handshake has been consumed, receive switches to
  `MSG_DONTWAIT`; it returns `-2` when no peer-wire bytes are ready, allowing
  the multi-peer coordinator pump to continue without blocking on an idle peer.
- The connection handle is owned by `ps5tc_peer_connection` and released by
  its existing close callback.

Initialize the adapter and pass the resulting operations to
`ps5tc_peer_connection_open()`:

```c
#include "peer_socket_posix.h"

ps5tc_peer_socket_ops socket_ops;
ps5tc_peer_connection connection = {0};

if (ps5tc_ps5_peer_socket_ops_init(&socket_ops) == 0) {
    /* Call ps5tc_peer_connection_open(&connection, &socket_ops, ...). */
}
```

Host CI exercises a loopback handshake, timeout/error input handling,
post-handshake nonblocking receive, send, and socket cleanup. The dedicated
PS5 SDK workflow compiles the adapter object against the pinned SDK headers.
Neither check replaces an actual native-title run on firmware 14.42.

## Rooted POSIX filesystem adapter

`ps5_storage_posix.c` implements the existing `ps5tc_storage_write_at_fn`
callback. Initialize a `ps5tc_ps5_storage` with a trusted, pre-created download
directory and pass `ps5tc_ps5_storage_write_at` plus the storage object to the
piece pipeline.

The adapter opens the root once and resolves every torrent-relative path using
directory handles and `openat` with `O_NOFOLLOW`. Missing parent directories
are created beneath the already-open root. Absolute paths, dot segments,
backslashes, symlinks, and non-regular destination files are rejected.
Writes use `pwrite` in a loop to handle short writes and interruptions.

The host test checks nested directory creation, positional writes, traversal
rejection, symlink rejection, and use-after-close. The pinned PS5 SDK workflow
compiles the adapter object; actual storage behavior still requires testing on
the target console and its mounted data directory.


## Native adapter smoke-test ELF

`smoke_test/main.c` is a standalone C test program compiled with the pinned
PS5 payload SDK. It runs two checks on the console:

- TCP loopback: opens the adapter connection to a local listener, receives a
  fixed 68-byte preface, sends a test string, receives a reply, and confirms
  that an idle established socket returns the adapter's would-block result.
- Filesystem: creates the configured writable root if absent, writes and reads
  a nested test file, and verifies that a symlink path is rejected.

The default storage root is `/data/ps5tc`. The test leaves
`/data/ps5tc/smoke/result.bin` as a small evidence file. It sends a final
system notification and exits nonzero if either test fails.

The GitHub workflow produces an ELF payload artifact. This is a compile
deliverable, not a signed ps5link native-title folder or a PKG. Actual execution
on firmware 14.42 remains a separate console-side validation step.

## Target validation

The candidate ps5link-sdk README currently reports testing on firmware 9.00.
The project target is firmware 14.42, so the native title must be tested on that
exact firmware before any compatibility claim is made.

The documented output is a folder-based title registered through
ShadowMountPlus. It is not automatically a conventional installable PKG.

## Portable native download-session controller

`src/bittorrent/download_session.c` composes the portable metainfo parser,
request scheduler, peer runtime, piece assembler and storage writer. It supports
single-file and multi-file metadata layouts, lazily allocates piece buffers as
blocks arrive, verifies each complete piece against the metainfo SHA-1, and
commits verified byte ranges through the caller-provided storage callback.

A native caller creates a session with `ps5tc_download_session_create()`,
supplies `ps5tc_ps5_peer_socket_ops`, `ps5tc_ps5_peer_listener_ops` and
`ps5tc_ps5_storage_write_at`, and sets `peer_runtime.listen_port` to the port
opened by the managed inbound listener. `ps5tc_download_session_announce()`
then obtains peers through the injected HTTP callback. Repeated calls to
`ps5tc_download_session_pump()` drive outbound and inbound connections,
peer-wire input, request scheduling and verified storage commits.

The controller currently consumes compact IPv4 peers supplied by an external
tracker-discovery caller. The tracker HTTP parser and announce builder exist,
but a concrete PS5 HTTP/HTTPS GET transport is still required. The host
integration test exercises a complete single-file transfer through a fake peer
and memory-backed storage; it does not replace a real firmware 14.42 test.


## Native download ELF

The ps5tc-native-download.elf artifact is a standalone C download runner built with the pinned PS5 payload SDK. It expects a BitTorrent v1 .torrent file at /data/ps5tc/input.torrent, creates /data/ps5tc/downloads, opens the inbound peer listener on TCP port 6881, announces to the torrent's primary announce URL, and downloads verified pieces into the storage root.

The CI build artifact is available from the [PS5 native adapter smoke-test workflow](https://github.com/turalnrl/ps5-torrent-client/actions/runs/53273986390) under the artifact name `ps5tc-ps5-native-download-elf`.

The runner currently supports plain HTTP tracker URLs through ps5tc_ps5_http_get; HTTPS-only trackers are rejected because a PS5 TLS transport has not yet been integrated. It does not yet accept magnet links, serve the web UI, persist resume state, or package as a signed PKG. Transfer execution and firmware 14.42 compatibility must be confirmed on the console.


See [the firmware 14.42 validation checklist](../docs/PS5_14_42_VALIDATION.md) for console-side smoke, download, multi-file and resume tests.
