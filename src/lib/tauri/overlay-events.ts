import { listen, type UnlistenFn } from "@tauri-apps/api/event";

import { OVERLAY_STATE_EVENT } from "$types/events";

/**
 * Subscribes to overlay presentation-state changes emitted by the Rust core
 * (the authoritative owner of the bar's window size). Resolves to an
 * unlisten function that must be called on teardown.
 */
export function onOverlayStateChanged(
  handler: (expanded: boolean) => void,
): Promise<UnlistenFn> {
  return listen<{ expanded: boolean }>(OVERLAY_STATE_EVENT, (event) =>
    handler(event.payload.expanded),
  );
}
