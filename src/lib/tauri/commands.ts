import { invoke } from "@tauri-apps/api/core";

import type { ClipSummary } from "$types/clip";

/** Fetches the most recent clips from the Rust core (empty until the store lands). */
export async function getRecentClips(): Promise<ClipSummary[]> {
  return invoke<ClipSummary[]>("get_recent_clips");
}

/**
 * Reports hover intent to the Rust core, which owns the bar's window size:
 * entering the strip expands the bar, leaving collapses it back.
 */
export async function setOverlayHover(hovering: boolean): Promise<void> {
  return invoke("set_overlay_hover", { hovering });
}
