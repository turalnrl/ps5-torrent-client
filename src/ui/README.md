# PS5 Torrent web UI

A framework-free Azerbaijani management UI built with HTML, CSS and vanilla JavaScript.

## Preview on Windows

From the repository root, open PowerShell and run:

```powershell
py -m http.server 8080
```

Then open:

`http://localhost:8080/src/ui/`

Stop the server with `Ctrl+C`.

Optional UI checks (Node.js 22+):

```powershell
node src/ui/tests/validate.mjs
```

The locale file is loaded from `locales/az.json`. A local HTTP server is recommended instead of opening the HTML file directly. If the locale request is unavailable, the UI has built-in Azerbaijani fallback strings.

## Structure

- `index.html` — screen markup and navigation
- `styles.css` — Liquid Glass visual system and responsive layouts
- `app.js` — screen switching, filters, source selection, validation and controller navigation
- `mock-data.js` — sample summary and torrent rows
- `tests/validate.mjs` — dependency-free structure, locale and mock-data checks

## Mock/API boundary

The UI reads its dashboard data from `window.PS5TC_MOCK`. Replace that data provider with an HTTP API adapter when the management server is implemented. The add action currently validates the selected local `.torrent` file or magnet URI and displays an API-not-connected message; it does not start a real torrent task or upload a file to a server.
