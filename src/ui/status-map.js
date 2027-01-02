/* Normalize engine states into stable UI filter groups and labels. */
(() => {
  "use strict";
  const states = Object.freeze({
    queued: Object.freeze({ filter: "downloading", labelKey: "status_queued" }),
    checking: Object.freeze({ filter: "downloading", labelKey: "status_checking" }),
    downloading: Object.freeze({ filter: "downloading", labelKey: "status_downloading" }),
    paused: Object.freeze({ filter: "downloading", labelKey: "status_paused" }),
    seeding: Object.freeze({ filter: "completed", labelKey: "status_seeding" }),
    completed: Object.freeze({ filter: "completed", labelKey: "status_completed" }),
    error: Object.freeze({ filter: "error", labelKey: "status_error" })
  });
  window.PS5TC_STATUS = Object.freeze({
    normalize(value) { return states[value] || states.error; }
  });
})();
