# Transmission RPC integration

The project currently targets the Transmission 4.1+ JSON-RPC 2.0 API. Transmission 4.1 changed RPC method and parameter names to snake_case and enabled JSON-RPC 2.0. This is intentionally not compatible with older 4.0.x RPC naming without a separate compatibility layer.

## Build the optional RPC adapter

Install CMake, a C++17 compiler, libcurl development headers and nlohmann-json 3.11+.

```sh
cmake -S . -B build \
  -DPS5TC_BUILD_TESTS=ON \
  -DPS5TC_WITH_TRANSMISSION_RPC=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Connect to Transmission

Create a TransmissionRpcConfig with the daemon's RPC endpoint. The default is:

```
http://127.0.0.1:9091/transmission/rpc
```

If RPC authentication is enabled, provide the username and password through runtime configuration. Do not commit credentials to the repository or hard-code them in the application.

The client handles the X-Transmission-Session-Id HTTP 409 challenge and retries the same JSON-RPC request. It supports magnet links and local .torrent files (the latter are read and sent as base64 metainfo, avoiding the removed legacy upload endpoint).

## Important platform limitation

This is a portable development-side RPC adapter that connects to an already-running Transmission daemon; it does not build, launch, or embed the daemon. It is not a PS5-native Transmission daemon. The separate native-title feasibility assessment is in [PS5_NATIVE_FEASIBILITY.md](PS5_NATIVE_FEASIBILITY.md). The PS5 build still needs a compatible SDK/toolchain, libcurl and JSON dependency ports, and a tested daemon/runtime strategy. No PS5 firmware 14.42 compatibility is claimed until built and tested on the console.

## Security

Keep the RPC endpoint bound to localhost or a trusted private interface. Use authentication if reachable by other devices, restrict the management API to the local network, and never expose the unauthenticated RPC endpoint to the public internet.
