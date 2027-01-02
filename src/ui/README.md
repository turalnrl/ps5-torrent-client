# PS5 Torrent web UI and HTTP API

The Azerbaijani Liquid Glass interface is built with plain HTML, CSS and vanilla JavaScript. When built with the optional Transmission RPC adapter on a POSIX host, the application also serves the UI and a local HTTP management API.

## Build the HTTP application

Install CMake, a C++17 compiler, libcurl development headers and nlohmann-json 3.11+.

```sh
cmake -S . -B build -DPS5TC_BUILD_TESTS=ON -DPS5TC_WITH_TRANSMISSION_RPC=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Run an existing Transmission 4.1+ daemon, then start the app from the repository root:

```sh
PS5TC_RPC_URL=http://127.0.0.1:9091/transmission/rpc ./build/ps5-torrent-client
```

Open `http://127.0.0.1:8080/src/ui/`.

### Runtime configuration

| Variable | Default | Purpose |
| --- | --- | --- |
| `PS5TC_HTTP_BIND` | `127.0.0.1` | IPv4 listen address |
| `PS5TC_HTTP_PORT` | `8080` | HTTP port |
| `PS5TC_HTTP_TOKEN` | empty | Bearer token; mandatory when binding beyond localhost |
| `PS5TC_RPC_URL` | `http://127.0.0.1:9091/transmission/rpc` | Transmission RPC endpoint |
| `PS5TC_RPC_USERNAME` | empty | Transmission RPC username |
| `PS5TC_RPC_PASSWORD` | empty | Transmission RPC password |
| `PS5TC_DOWNLOAD_DIR` | `/data/ps5tc` | Torrent destination directory |
| `PS5TC_UI_DIR` | `src/ui` | UI asset directory |
| `PS5TC_LOCALE_FILE` | `locales/az.json` | Azerbaijani locale file |

For LAN access, set a long random `PS5TC_HTTP_TOKEN`, bind to the console's LAN address (or `0.0.0.0`), and enter the token in the UI's API token field. Do not expose this HTTP service or Transmission RPC directly to the public internet. The current HTTP server is a small single-client-at-a-time service intended for a trusted home network, not an internet-facing production server.

## HTTP API

All API responses are JSON. When a token is configured, send `Authorization: Bearer <token>`.

- `GET /api/health` — service health.
- `GET /api/torrents` — current torrent list and byte/rate counters.
- `POST /api/torrents/magnet` — JSON body `{"magnet_uri":"magnet:?..." }`.
- `POST /api/torrents/file` — multipart form upload; file field name `torrent`; maximum 16 MiB.
- `POST /api/torrents/{hash}/pause` — pause.
- `POST /api/torrents/{hash}/resume` — resume.
- `POST /api/torrents/{hash}/remove` — JSON body `{"delete_data":false}`; data is retained by default.

The browser refreshes torrent state every 2.5 seconds. File uploads are streamed from the browser to the local HTTP service, then handed to the Transmission RPC adapter.

## Preview without the API

From the repository root:

```powershell
py -m http.server 8080
```

Open `http://localhost:8080/src/ui/`. Static preview uses mock data; add/pause/resume/remove operations require the C++ HTTP service above.

Optional UI checks (Node.js 22+):

```powershell
node src/ui/tests/validate.mjs
```

## Structure

- `index.html` — screen markup and navigation
- `styles.css` — Liquid Glass visual system and responsive layouts
- `app.js` — live API polling, add torrent, actions, filters and controller navigation
- `status-map.js` — normalizes engine states into UI filter groups and Azerbaijani status keys
- `mock-data.js` — sample dashboard data used only when the API is unavailable
- `tests/validate.mjs` — dependency-free UI structure, locale, API-hook, torrent-state and mock-data checks
- `../http/http_server.cpp` — local HTTP service and JSON API
