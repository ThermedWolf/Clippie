/** Event names emitted by the Clippie Rust core. */

/** Fired whenever a new clip is captured; payload is a `ClipSummary`. */
export const CLIPBOARD_UPDATED_EVENT = "clippie://clipboard-updated";

/**
 * Fired when the overlay bar's presentation state changes
 * (strip ↔ expanded bar); payload is `{ expanded: boolean }`.
 */
export const OVERLAY_STATE_EVENT = "clippie://overlay-state";
