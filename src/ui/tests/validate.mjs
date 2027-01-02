import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

const read = (path) => readFileSync(new URL(path, import.meta.url), "utf8");
const html = read("../index.html");
const css = read("../styles.css");
const app = read("../app.js");
const mockSource = read("../mock-data.js");
const statusSource = read("../status-map.js");
const locale = JSON.parse(read("../../../locales/az.json"));

for (const id of ["downloads-screen", "add-screen", "download-list", "torrent-file", "magnet-uri", "start-download", "download-feedback"]) {
  assert.match(html, new RegExp('id="' + id + '"'), "Missing UI element: " + id);
}
assert.match(css, /@media\(min-width:1600px\)/, "Missing large TV layout");
assert.match(css, /@media\(max-width:600px\)/, "Missing phone layout");
assert.match(app, /ArrowRight/);
assert.match(app, /ArrowLeft/);
assert.match(app, /ArrowDown/);
assert.match(app, /ArrowUp/);
assert.match(app, /aria-pressed/);
assert.match(html, /aria-pressed="true"/);
assert.match(app, /startDownload/);
assert.match(app, /MAX_TORRENT_BYTES/);
assert.match(app, /itemPercent/);
assert.match(app, /refreshDownloads/);
assert.match(app, /PS5TC_STATUS\.normalize/);
assert.match(app, /apiRequest/);
assert.match(app, /#download-feedback/);
assert.match(app, /\/api\/torrents\/file/);
assert.match(app, /\/api\/torrents\/magnet/);
assert.match(html, /id="api-token"/);
assert.match(html, /id="api-status"/);
assert.match(html, /status-map\.js/);
assert.ok(locale.file_too_large, "Torrent size validation message is missing");
assert.ok(locale.downloads && locale.add_torrent && locale.start_download, "Required Azerbaijani locale strings are missing");
assert.ok(locale.status_queued && locale.status_checking && locale.status_paused && locale.status_seeding && locale.status_error, "Torrent state labels are incomplete");

const statusContext = { window: {} };
vm.runInNewContext(statusSource, statusContext);
const normalize = statusContext.window.PS5TC_STATUS.normalize;
assert.equal(normalize("queued").filter, "downloading");
assert.equal(normalize("checking").labelKey, "status_checking");
assert.equal(normalize("paused").filter, "downloading");
assert.equal(normalize("paused").labelKey, "status_paused");
assert.equal(normalize("seeding").filter, "completed");
assert.equal(normalize("seeding").canPause, true);
assert.equal(normalize("completed").canPause, false);
assert.equal(normalize("error").filter, "error");

const context = { window: {} };
vm.runInNewContext(mockSource, context);
assert.equal(context.window.PS5TC_MOCK.downloads.length, 3);
assert.equal(context.window.PS5TC_MOCK.summary.percent, 68);
console.log("UI validation passed: screens, responsive breakpoints, controller keys, live API hooks, locale and mock data.");
