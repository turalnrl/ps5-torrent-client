/* Normalize engine states into stable UI filter groups and labels. */
(() => {
  "use strict";
  const states = Object.freeze({
    queued: Object.freeze({ filter: "downloading", labelKey: "status_queued", canPause: true }),
    checking: Object.freeze({ filter: "downloading", labelKey: "status_checking", canPause: true }),
    downloading: Object.freeze({ filter: "downloading", labelKey: "status_downloading", canPause: true }),
    paused: Object.freeze({ filter: "downloading", labelKey: "status_paused", canPause: true }),
    seeding: Object.freeze({ filter: "completed", labelKey: "status_seeding", canPause: true }),
    completed: Object.freeze({ filter: "completed", labelKey: "status_completed", canPause: false }),
    error: Object.freeze({ filter: "error", labelKey: "status_error", canPause: false })
  });
  window.PS5TC_STATUS = Object.freeze({
    normalize(value) { return states[value] || states.error; }
  });
})();
