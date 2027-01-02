# PS5 firmware 14.42 validation plan

This checklist is for the native C payload ELF artifacts. A successful GitHub
build is not proof of runtime compatibility. Record the console firmware,
loader version, date and each result before treating the PS5 target as verified.

## Preconditions

- PS5 is running firmware 14.42.
- A compatible ELF/payload loader is installed and can launch the adapter smoke
  test ELF. The artifact is not a signed PKG or a native-title folder.
- Console has network access to an HTTP tracker and peer addresses.
- TCP port 6881 is available for the inbound peer listener. Router/NAT
  configuration may still prevent inbound peers from reaching the console.
- The torrent is BitTorrent v1 and has a usable plain HTTP announce URL.
  HTTPS-only trackers are not supported by the current PS5 HTTP adapter.

## 1. Adapter smoke test

1. Download the `ps5tc-ps5-native-download-elf` artifact from the
   [PS5 native adapter smoke-test workflow](https://github.com/turalnrl/ps5-torrent-client/actions/runs/53273986390).
2. Launch `ps5tc-adapter-smoke.elf` using the same loader used for other
   payload ELFs.
3. Expected notification:

   `PS5TC: TCP PASS | Listener PASS | Storage PASS (PASS, errno=0)`

4. Confirm `/data/ps5tc/smoke/result.bin` exists. The smoke test intentionally
   leaves this small evidence file.
5. If TCP fails, record the full notification and loader output. If Listener
   fails, check whether port 51413 is already occupied. If Storage fails,
   check that `/data/ps5tc` is mounted and writable.

## 2. Native download test

1. Copy a small, legal BitTorrent v1 test torrent to
   `/data/ps5tc/input.torrent` using the console's normal file-transfer
   method.
2. Prefer a torrent with a plain HTTP tracker and a small single-file payload
   for the first run.
3. Launch `ps5tc-native-download.elf`.
4. Expected notifications include session start, tracker peer count, periodic
   piece/byte progress and a completion notification.
5. Confirm downloaded data is beneath `/data/ps5tc/downloads`.
6. Verify the output independently against the torrent's piece hashes or a
   trusted published checksum.

## 3. Multi-file and resume tests

- Repeat with a small multi-file torrent and verify every file path is beneath
  `/data/ps5tc/downloads`.
- Stop the runner gracefully if the loader supports SIGTERM/SIGINT delivery.
  Relaunch it and confirm previously complete pieces are SHA-1 checked and
  reused. Forced power-off cannot send a tracker stopped event.
- Corrupt one byte in an existing downloaded piece, relaunch, and confirm that
  piece is re-downloaded rather than trusted.
- Confirm symlink/traversal paths are rejected by the rooted storage adapter.

## 4. Known expected limitations

- Magnet links and metadata exchange are not implemented in the native runner.
- HTTPS trackers, DHT, PEX, µTP and upload/seeding are not implemented.
- The native runner does not host the web UI or local management API.
- A successful ELF build or host test does not establish firmware 14.42 runtime
  compatibility.

## Result record

| Test | Result | Evidence |
|---|---|---|
| Smoke TCP | Not run | |
| Smoke listener | Not run | |
| Smoke storage | Not run | |
| Single-file download | Not run | |
| Multi-file download | Not run | |
| Resume verification | Not run | |
| Corrupt-piece redownload | Not run | |
