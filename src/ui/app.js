(() => {
  "use strict";
  const $ = (selector, root = document) => root.querySelector(selector);
  const $$ = (selector, root = document) => [...root.querySelectorAll(selector)];
  const state = { screen: "downloads", filter: "all", source: "file", locale: {}, apiData: null, apiConnected: false };
  const fallback = {
    local_ui:"Lokal idarəetmə",overview:"İCMAL",downloads_subtitle:"Yükləmələrinizə nəzarət edin.",overall_progress:"ÜMUMİ İRƏLİLƏYİŞ",active_downloads:"Aktiv yükləmələr",live:"CANLI",completed:"tamamlanıb",downloading_now:"hazırda yüklənir",downloaded:"yüklənib",total_size:"ümumi həcm",session_progress:"Cari sessiya",network_activity:"ŞƏBƏKƏ FƏALLIĞI",transfer_speed:"Transfer sürəti",download_speed:"Yükləmə sürəti",upload_speed:"Göndərmə sürəti",network_stable:"Şəbəkə sabitdir",connected:"Qoşulub",library:"KİTABXANA",your_downloads:"Yükləmələriniz",all:"Hamısı",active:"Aktiv",finished:"Bitənlər",new_transfer:"YENİ TRANSFER",add_subtitle:"Yeni yükləmə mənbəyi seçin.",source:"MƏNBƏ",choose_source:"Torrent mənbəyini seçin",torrent_file:"Torrent faylı",magnet_link:"Magnet link",drop_file:".torrent faylını seçin",drop_hint:"Faylı bura sürükləyin və ya seçmək üçün klikləyin",no_file:"Hələ fayl seçilməyib",magnet_uri:"Magnet URI",magnet_hint:"Magnet linkini tam şəkildə daxil edin.",destination:"TƏYİNAT",download_location:"Yükləmə qovluğu",save_to:"Fayllar burada saxlanılacaq",folder_note:"Standart yükləmə qovluğu. API inteqrasiyası zamanı dəyişdirilə bilər.",local_storage:"Yükləmələr lokal yaddaşda saxlanılır.",review_before_start:"Başlamazdan əvvəl mənbəni yoxlayın.",start_download:"Yükləməyə başla",local_network_ui:"Lokal şəbəkə idarəetmə interfeysi",status_downloading:"Yüklənir",status_queued:"Növbədə",status_checking:"Yoxlanılır",status_paused:"Dayandırılıb",status_seeding:"Paylanır",status_error:"Xəta",status_completed:"Tamamlandı",file_selected:"Seçilmiş fayl",invalid_file:"Yalnız .torrent faylı seçin.",magnet_required:"Düzgün magnet linki daxil edin.",ready_file:"Fayl hazırdır. Real yükləmə üçün HTTP API bağlantısı tələb olunur.",ready_magnet:"Magnet link qəbul edildi. Real yükləmə üçün HTTP API bağlantısı tələb olunur.",api_connected:"Serverə qoşulub",api_disconnected:"Server əlçatan deyil"
  };

  function t(key) { return state.locale[key] || fallback[key] || key; }
  function applyLocale() {
    $$("[data-i18n]").forEach(el => { el.textContent = t(el.dataset.i18n); });
    document.documentElement.lang = "az";
  }
  async function loadLocale() {
    try {
      const response = await fetch("../../locales/az.json", { cache: "no-store" });
      if (response.ok) state.locale = await response.json();
    } catch (_) { /* fallback strings keep file:// previews usable */ }
    applyLocale();
    renderDownloads();
  }
  function showScreen(screen) {
    state.screen = screen;
    $$(".screen").forEach(el => el.classList.toggle("active", el.id === (screen === "add" ? "add-screen" : "downloads-screen")));
    $$(".nav-item").forEach(el => {
      const active = el.dataset.screen === screen;
      el.classList.toggle("active", active);
      if (active) el.setAttribute("aria-current", "page"); else el.removeAttribute("aria-current");
    });
    $("#add-feedback").textContent = "";
    $("#download-feedback").textContent = "";
    window.scrollTo({ top: 0, behavior: "smooth" });
  }
  function renderDownloads() {
    const data = state.apiData || window.PS5TC_MOCK || { downloads: [], summary: {} };
    const summary = data.summary || {};
    const percent = Math.max(0, Math.min(100, Number(summary.percent ?? 0)));
    $("#overall-percent").innerHTML = percent + "<span>%</span>";
    $(".ring-value").style.strokeDashoffset = String(477.5 * (1 - percent / 100));
    $(".progress-ring").setAttribute("aria-label", "Ümumi yükləmə " + percent + " faiz");
    $("#active-count").textContent = summary.active ?? 0;
    $("#total-size").innerHTML = (summary.downloaded || "0 GB").replace(" GB", ' <small>GB</small>');
    $("#total-volume").innerHTML = (summary.total || "0 GB").replace(" GB", ' <small>GB</small>');
    $("#session-time").textContent = summary.session || "00:00:00";
    $("#download-speed").innerHTML = (summary.downloadSpeed || "0 MB/s").replace(" MB/s", ' <em>MB/s</em>');
    $("#upload-speed").innerHTML = (summary.uploadSpeed || "0 MB/s").replace(" MB/s", ' <em>MB/s</em>');
    const list = $("#download-list");
    const items = (data.downloads || []).filter(item => state.filter === "all" || item.state === state.filter);
    list.innerHTML = items.map(item => {
      const completed = item.state === "completed";
      const failed = item.state === "error";
      const paused = item.engineState === "paused";
      const itemPercent = Math.max(0, Math.min(100, Number(item.percent) || 0));
      const action = paused ? "resume" : "pause";
      const canPause = item.canPause === true || (!completed && !failed);
      const controls = state.apiConnected ? '<div class="item-actions">' + (canPause ? '<button type="button" data-action="' + action + '" data-id="' + escapeHtml(item.id) + '" aria-label="' + (action === "resume" ? t("resume") : t("pause")) + '">' + (action === "resume" ? "▶" : "Ⅱ") + '</button>') + '<button type="button" data-action="remove" data-id="' + escapeHtml(item.id) + '" aria-label="' + t("remove") + '">×</button></div>' : "";
      return '<article class="download-item" tabindex="0" aria-label="' + escapeHtml(item.name) + '">' +
        '<div class="file-tile" aria-hidden="true">▤</div><div class="torrent-info"><strong title="' + escapeHtml(item.name) + '">' + escapeHtml(item.name) + '</strong><small>' + escapeHtml(item.detail) + '</small></div>' +
        '<div class="item-progress"><div class="progress-label"><span>' + (item.stateLabel || (completed ? t("status_completed") : t("status_downloading"))) + '</span><span>' + itemPercent + '%</span></div><div class="progress-track"><div class="progress-fill" style="width:' + itemPercent + '%"></div></div></div>' +
        '<div class="item-meta"><strong>' + (completed ? item.size : (failed || paused ? "—" : item.speed)) + '</strong><small>' + escapeHtml(completed ? item.downloaded : (failed ? (item.detail || t("status_error")) : (paused ? t("status_paused") : item.eta))) + '</small></div>' + controls + '</article>';
    }).join("");
    if (!items.length) list.innerHTML = '<p class="muted">' + escapeHtml(t("empty_downloads")) + '</p>';
  }
  function escapeHtml(value) {
    return String(value).replace(/[&<>"']/g, char => ({ "&":"&amp;", "<":"&lt;", ">":"&gt;", '"':"&quot;", "'":"&#39;" })[char]);
  }
  function setSource(source) {
    state.source = source;
    $$(".source-option").forEach(button => {
      const selected = button.dataset.source === source;
      button.classList.toggle("selected", selected);
      button.setAttribute("aria-selected", String(selected));
    });
    $("#file-panel").hidden = source !== "file";
    $("#magnet-panel").hidden = source !== "magnet";
  }
  const MAX_TORRENT_BYTES = 16 * 1024 * 1024;
  function handleFile(file) {
    if (!file) return;
    if (!file.name.toLowerCase().endsWith(".torrent")) {
      $("#file-name").textContent = t("invalid_file");
      $("#file-name").classList.add("error");
      $("#torrent-file").value = "";
      return;
    }
    if (file.size > MAX_TORRENT_BYTES) {
      $("#file-name").textContent = t("file_too_large");
      $("#file-name").classList.add("error");
      $("#torrent-file").value = "";
      return;
    }
    $("#file-name").textContent = t("file_selected") + ": " + file.name + " · " + (file.size / 1024 / 1024).toFixed(2) + " MB";
    $("#file-name").classList.remove("error");
  }

  async function apiRequest(path, options = {}) {
    const headers = new Headers(options.headers || {});
    const token = $("#api-token") ? $("#api-token").value.trim() : "";
    if (token) headers.set("Authorization", "Bearer " + token);
    if (options.body && !(options.body instanceof FormData)) headers.set("Content-Type", "application/json");
    const response = await fetch(path, { ...options, headers, cache: "no-store" });
    let payload = {};
    try { payload = await response.json(); } catch (_) {}
    if (!response.ok) throw new Error(payload.error || response.statusText);
    return payload;
  }
  function bytes(value) {
    let amount = Number(value) || 0, unit = 0;
    const units = ["B", "KB", "MB", "GB", "TB"];
    while (amount >= 1024 && unit < units.length - 1) { amount /= 1024; unit++; }
    return amount.toFixed(unit > 1 ? 2 : 0) + " " + units[unit];
  }
  async function refreshDownloads() {
    try {
      const response = await apiRequest("/api/torrents");
      const items = response.torrents || [];
      const total = items.reduce((sum, item) => sum + Number(item.total_bytes || 0), 0);
      const downloaded = items.reduce((sum, item) => sum + Number(item.downloaded_bytes || 0), 0);
      const progressBytes = items.reduce((sum, item) => sum + Number(item.total_bytes || 0) * Math.max(0, Math.min(100, Number(item.percent) || 0)) / 100, 0);
      const down = items.reduce((sum, item) => sum + Number(item.download_rate_bps || 0), 0);
      const up = items.reduce((sum, item) => sum + Number(item.upload_rate_bps || 0), 0);
      state.apiData = {
        summary: { percent: total ? Math.round(progressBytes / total * 100) : 0,
          active: items.filter(item => item.state === "downloading").length,
          downloaded: bytes(downloaded), total: bytes(total), session: "Canlı",
          downloadSpeed: bytes(down) + "/s", uploadSpeed: bytes(up) + "/s" },
        downloads: items.map(item => ({ id: item.id, name: item.name,
          detail: item.error || item.warning || item.state, engineState: item.state, ...(() => { const normalized = window.PS5TC_STATUS.normalize(item.state); return { state: normalized.filter, stateLabel: t(normalized.labelKey), canPause: normalized.canPause }; })(),
          percent: item.percent, size: bytes(item.total_bytes), downloaded: bytes(item.downloaded_bytes),
          speed: bytes(item.download_rate_bps) + "/s", eta: item.state }))
      };
      state.apiConnected = true;
      $("#api-status").textContent = t("api_connected");
      renderDownloads();
    } catch (_) {
      state.apiConnected = false;
      $("#api-status").textContent = t("api_disconnected");
      state.apiData = null;
      renderDownloads();
    }
  }

  async function startDownload() {
    const feedback = $("#add-feedback");
    if (!state.apiConnected) { feedback.textContent = t("api_disconnected"); return; }
    try {
      if (state.source === "file") {
        const file = $("#torrent-file").files[0];
        if (!file || !file.name.toLowerCase().endsWith(".torrent")) {
          feedback.textContent = t("invalid_file"); return;
        }
        if (file.size > MAX_TORRENT_BYTES) {
          feedback.textContent = t("file_too_large"); return;
        }
        const form = new FormData();
        form.append("torrent", file, file.name);
        await apiRequest("/api/torrents/file", { method: "POST", body: form });
      } else {
        const magnet = $("#magnet-uri").value.trim();
        if (!/^magnet:\?xt=urn:btih:[a-zA-Z0-9]{32,40}/i.test(magnet)) {
          feedback.textContent = t("magnet_required"); return;
        }
        await apiRequest("/api/torrents/magnet", {
          method: "POST", body: JSON.stringify({ magnet_uri: magnet })
        });
      }
      feedback.textContent = "Torrent əlavə edildi.";
      await refreshDownloads();
      showScreen("downloads");
    } catch (error) {
      feedback.textContent = error.message || t("api_error");
    }
  }

  $$("[data-screen]").forEach(button => button.addEventListener("click", () => showScreen(button.dataset.screen)));
  $$(".filter").forEach(button => button.addEventListener("click", () => {
    state.filter = button.dataset.filter;
    $(".filter").forEach(item => {
      const selected = item === button;
      item.classList.toggle("active", selected);
      item.setAttribute("aria-pressed", String(selected));
    });
    renderDownloads();
  }));
  $(".source-option").forEach(button => button.addEventListener("click", () => setSource(button.dataset.source)));
  $("#download-list").addEventListener("click", async event => {
    const button = event.target.closest("button[data-action]");
    if (!button) return;
    if (button.dataset.action === "remove" && !window.confirm(t("confirm_remove"))) return;
    button.disabled = true;
    try {
      const action = button.dataset.action;
      await apiRequest("/api/torrents/" + encodeURIComponent(button.dataset.id) + "/" + action, {
        method: "POST", body: action === "remove" ? JSON.stringify({ delete_data: false }) : "{}"
      });
      await refreshDownloads();
    } catch (error) {
      $("#download-feedback").textContent = error.message || t("api_error");
    } finally { button.disabled = false; }
  });
  $("#torrent-file").addEventListener("change", event => handleFile(event.target.files[0]));
  $("#api-token").addEventListener("change", refreshDownloads);
  $("#start-download").addEventListener("click", startDownload);
  const dropzone = $(".dropzone");
  ["dragenter", "dragover"].forEach(type => dropzone.addEventListener(type, event => { event.preventDefault(); dropzone.classList.add("dragging"); }));
  ["dragleave", "drop"].forEach(type => dropzone.addEventListener(type, event => { event.preventDefault(); dropzone.classList.remove("dragging"); }));
  dropzone.addEventListener("drop", event => {
    const file = event.dataTransfer.files[0];
    if (file) {
      try { const transfer = new DataTransfer(); transfer.items.add(file); $("#torrent-file").files = transfer.files; } catch (_) {}
      handleFile(file);
    }
  });

  // Directional navigation for a TV remote/controller. Inputs retain normal text editing.
  document.addEventListener("keydown", event => {
    if (!["ArrowRight", "ArrowLeft", "ArrowDown", "ArrowUp"].includes(event.key)) return;
    const target = event.target;
    if (target.matches("input,textarea,select,[contenteditable=true]")) return;
    const focusables = $$('button:not(:disabled):not([hidden]),a[href],input:not([disabled]):not([hidden]),[tabindex="0"]:not([hidden])')
      .filter(el => el.getClientRects().length && !el.closest("[hidden]"));
    const current = focusables.indexOf(document.activeElement);
    if (current < 0) return;
    const vertical = event.key === "ArrowDown" || event.key === "ArrowUp";
    const sign = event.key === "ArrowDown" || event.key === "ArrowRight" ? 1 : -1;
    const from = focusables[current].getBoundingClientRect();
    const cx = from.left + from.width / 2, cy = from.top + from.height / 2;
    let best = null, bestScore = Infinity;
    focusables.forEach((el, index) => {
      if (index === current) return;
      const r = el.getBoundingClientRect(), x = r.left + r.width / 2, y = r.top + r.height / 2;
      const primary = vertical ? (y - cy) * sign : (x - cx) * sign;
      if (primary <= 2) return;
      const secondary = vertical ? Math.abs(x - cx) : Math.abs(y - cy);
      const score = primary + secondary * 2.2;
      if (score < bestScore) { bestScore = score; best = el; }
    });
    if (best) { event.preventDefault(); best.focus(); }
  });
  loadLocale();
  renderDownloads();
  refreshDownloads();
  window.setInterval(refreshDownloads, 2500);
})();
