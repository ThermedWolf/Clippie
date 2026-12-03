//! Overlay bar presentation state: thin strip (collapsed) ↔ full bar (expanded).
//!
//! The default visible state is a thin strip docked to the screen edge; hover
//! transiently expands it to the full bar and leaving the pointer collapses it
//! again. The Rust core owns this state because it owns the window: the
//! compositor-side geometry must track the state on every change (see
//! [`set_overlay_window_size`]), and the frontend renders whatever the state
//! event ([`OVERLAY_STATE_EVENT`]) tells it.
//!
//! Reveal (Ctrl+Alt+V) always lands on [`OverlayState::Collapsed`] — hover
//! expansion is transient and pointer-driven, never a mode.

use std::sync::atomic::{AtomicU8, Ordering};

use serde::Serialize;
use tauri::{AppHandle, Emitter, LogicalSize, Manager};

/// Label of the overlay window; mirrors [`crate::OVERLAY_WINDOW_LABEL`] but
/// usable from tests and non-Linux builds without pulling in lib.
pub const OVERLAY_LABEL: &str = "overlay";

/// Logical width of the overlay window in both states.
pub const OVERLAY_WIDTH: f64 = 420.0;
/// Logical height of the collapsed strip affordance (product spec: 8–12 px).
pub const OVERLAY_HEIGHT_COLLAPSED: f64 = 10.0;
/// Logical height of the fully expanded bar (mark + count + clips).
pub const OVERLAY_HEIGHT_EXPANDED: f64 = 56.0;

/// Event pushed to the frontend whenever the overlay presentation state
/// changes. Must match `OVERLAY_STATE_EVENT` in `src/types/events.ts`.
pub const OVERLAY_STATE_EVENT: &str = "clippie://overlay-state";

/// The two presentation states of the overlay bar.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum OverlayState {
    /// Thin strip docked to the edge; the default visible state.
    Collapsed = 0,
    /// Full bar; transient while the pointer hovers (or the bar is pinned).
    Expanded = 1,
}

impl OverlayState {
    /// Window size (logical px) for this state. The width never changes so
    /// the strip and the bar share the same horizontal footprint.
    pub fn window_size(self) -> LogicalSize<f64> {
        let height = match self {
            OverlayState::Collapsed => OVERLAY_HEIGHT_COLLAPSED,
            OverlayState::Expanded => OVERLAY_HEIGHT_EXPANDED,
        };
        LogicalSize::new(OVERLAY_WIDTH, height)
    }
}

/// The presentation state the frontend should render for `hovering` (and the
/// user's pin). Pure so the state decision stays unit-testable.
pub fn overlay_state_for_hover(hovering: bool) -> OverlayState {
    if hovering {
        OverlayState::Expanded
    } else {
        OverlayState::Collapsed
    }
}

/// Current presentation state, as tracked by the running daemon.
pub fn current_overlay_state(app: &AppHandle) -> OverlayState {
    match app.try_state::<OverlayStateCell>() {
        Some(cell) => cell.get(),
        None => OverlayState::Collapsed,
    }
}

/// Applies the state implied by `hovering`; a no-op when nothing changes.
pub fn apply_hover_state(app: &AppHandle, hovering: bool) {
    transition_overlay_to(app, overlay_state_for_hover(hovering));
}

/// Moves the overlay window to `target` (resizing it) and notifies the
/// frontend. Identical target states are ignored so hover chatter does not
/// spam resizes or events.
pub fn transition_overlay_to(app: &AppHandle, target: OverlayState) {
    if current_overlay_state(app) == target {
        return;
    }
    if let Err(error) = set_overlay_window_size(app, target) {
        eprintln!("[clippie:overlay] could not resize bar to {target:?}: {error}");
        return;
    }
    track_overlay_state(app, target);
    if let Err(error) = app.emit(OVERLAY_STATE_EVENT, OverlayStatePayload::from(target)) {
        eprintln!("[clippie:overlay] could not notify frontend of state change: {error}");
    }
    eprintln!("[clippie:overlay] state → {target:?}");
}

/// Resizes the overlay window to the given state's size. On Hyprland this
/// must go through the compositor (`crate::hyprland`): a mapped Wayland
/// GTK toplevel refuses every client-side resize mechanism, while the
/// compositor honors `hl.dsp.window.resize` — but only when the GTK window
/// is marked resizable, which is why `tauri.conf.json` sets `resizable: true`
/// despite the bar never being user-resizable (no borders, no focus). X11 and
/// Windows resize fine from the client side.
pub(crate) fn set_overlay_window_size(app: &AppHandle, target: OverlayState) -> Result<(), String> {
    #[cfg(target_os = "linux")]
    if crate::hyprland::is_hyprland_session() {
        return crate::hyprland::resize_bar_window(target, crate::hyprland::DEFAULT_BAR_POSITION);
    }

    let Some(overlay) = app.get_webview_window(OVERLAY_LABEL) else {
        return Err("overlay window not found".into());
    };
    overlay
        .set_size(target.window_size())
        .map_err(|error| error.to_string())
}

/// Records `state` as the current presentation state for later transitions.
fn track_overlay_state(app: &AppHandle, state: OverlayState) {
    if let Some(cell) = app.try_state::<OverlayStateCell>() {
        cell.set(state);
        return;
    }
    app.manage(OverlayStateCell(AtomicU8::new(state as u8)));
}

/// Atomic holder so the state survives across command handlers on any thread.
struct OverlayStateCell(AtomicU8);

impl OverlayStateCell {
    fn get(&self) -> OverlayState {
        match self.0.load(Ordering::Relaxed) {
            1 => OverlayState::Expanded,
            _ => OverlayState::Collapsed,
        }
    }

    fn set(&self, state: OverlayState) {
        self.0.store(state as u8, Ordering::Relaxed);
    }
}

/// Payload of [`OVERLAY_STATE_EVENT`]; the frontend renders purely from this.
#[derive(Debug, Clone, Copy, Serialize)]
pub struct OverlayStatePayload {
    expanded: bool,
}

impl From<OverlayState> for OverlayStatePayload {
    fn from(state: OverlayState) -> Self {
        OverlayStatePayload {
            expanded: state == OverlayState::Expanded,
        }
    }
}

/// Tauri command: the pointer entered (`true`) or left (`false`) the bar.
#[tauri::command]
pub fn set_overlay_hover(app: AppHandle, hovering: bool) {
    apply_hover_state(&app, hovering);
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn collapsed_window_is_the_thin_strip() {
        let size = OverlayState::Collapsed.window_size();
        assert_eq!(size.width, 420.0);
        assert!((8.0..=12.0).contains(&size.height), "strip must stay in the 8–12 px spec");
    }

    #[test]
    fn expanded_window_keeps_the_phase_0_bar_height() {
        let size = OverlayState::Expanded.window_size();
        assert_eq!((size.width, size.height), (420.0, 56.0));
    }

    #[test]
    fn hover_expands_and_leaving_collapses() {
        assert_eq!(overlay_state_for_hover(true), OverlayState::Expanded);
        assert_eq!(overlay_state_for_hover(false), OverlayState::Collapsed);
    }

    #[test]
    fn payload_flags_expansion() {
        assert!(!bool_from(OverlayStatePayload::from(OverlayState::Collapsed)));
        assert!(bool_from(OverlayStatePayload::from(OverlayState::Expanded)));
    }

    fn bool_from(payload: OverlayStatePayload) -> bool {
        payload.expanded
    }
}
