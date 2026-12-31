# Native PS5 feasibility assessment

**Target console:** PS5 firmware 14.42  
**Current console environment reported by the project owner:** Kstuff + ShadowMountPlus  
**Status:** research-backed candidate selected; target-firmware validation is still required.

## Executive decision

The project should investigate a **native title** workflow rather than assuming a generic payload can be packaged as a normal PS5 application.

The current candidate is [Rufidj/ps5link-sdk](https://github.com/Rufidj/ps5link-sdk), used with the separate [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk) toolchain and SharpProspero signing utilities. ps5link describes a folder-based native title which can be registered with ShadowMountPlus. Its README currently reports testing on firmware 9.00 only; it does not establish compatibility with firmware 14.42.

The SDK is a candidate, not a verified dependency for this project. Do not build or distribute a PS5 binary until the exact toolchain, signing flow, firmware compatibility and console launch have been tested.

## Why PS5Dev/PS5SDK is not the primary application target

[PS5Dev/PS5SDK](https://github.com/PS5Dev/PS5SDK) describes itself as a work-in-progress SDK primarily for WebKit-loaded ELF payloads and simple homebrew. Its README says it cannot currently build full proper applications and that C++ STL support is not available. This conflicts with the current application's use of C++17, STL, libcurl and nlohmann-json.

It may still be useful for payload experiments, but it is not the selected route for a persistent, user-facing torrent application.

## Candidate native-title workflow

The ps5link-sdk documentation describes this flow:

1. Compile native C source with `prospero-clang` from ps5-payload-sdk.
2. Link the objects with ps5link and its PS5 startup object.
3. Sign the resulting ELF using SharpProspero's `self --sign` utility.
4. Assemble a title folder containing `eboot.bin`, `sce_sys/param.json`, an icon, and a firmware-matched `sce_module/libc.prx`.
5. Copy/register the folder through the supported ShadowMountPlus workflow.

The SDK README states that the title ships its own signed `libc.prx`, matching the console firmware, and that this Sony module cannot be redistributed. A legitimate, firmware-compatible source for this file is therefore a packaging prerequisite.

## Firmware 14.42 risk

- ps5link-sdk's published README says it was tested on firmware 9.00; other firmware versions are untested.
- Kstuff support for a firmware profile does not by itself prove that a particular native title, linker output, system import set, or signing flow works on that firmware.
- The project's owner reports firmware 14.42 with Kstuff and ShadowMountPlus. The exact versions and successful launch of a minimal ps5link title have not yet been independently verified.
- Do not assume a PKG is the first deliverable. The documented ps5link route currently produces a folder-based title for ShadowMountPlus registration.

## Torrent-engine implications

The current Transmission RPC client is a **portable desktop-side integration**. It connects to an already-running Transmission daemon; it does not build or embed the daemon.

It is not yet a PS5 engine:
- Transmission is a C++ project with a substantial dependency graph.
- The PS5Dev/PS5SDK route does not provide C++ STL support.
- ps5link-sdk describes native C title examples and says C++ is untested.
- libcurl, libevent and Transmission's other required libraries would need compatible PS5 builds and imports.

Therefore, retain the Transmission RPC adapter as a portable development/test component. Do not link it into a PS5 target until a real PS5-compatible dependency/runtime proof exists. The native engine choice remains open between proving a supported C++/dependency port and implementing a smaller C-based BitTorrent engine.

## Validation gates

- [ ] Obtain and pin exact ps5link-sdk, ps5-payload-sdk and SharpProspero revisions.
- [ ] Build the minimal C native-title probe with the selected toolchain.
- [ ] Produce a correctly signed title folder using a firmware-matched, lawfully sourced `libc.prx`.
- [ ] Register and launch the probe through ShadowMountPlus on firmware 14.42.
- [ ] Verify basic filesystem, socket and thread APIs needed by a torrent engine.
- [ ] Only then select and port the BitTorrent engine.
- [ ] Test sustained download, pause/resume, storage persistence and shutdown on the console.

## Current conclusion

A native title is technically more aligned with the requested console application than a generic ELF payload. However, **firmware 14.42 launch compatibility is an unresolved blocker**. The next implementation milestone is a minimal native C title probe, not a Transmission build or a promised PKG.
