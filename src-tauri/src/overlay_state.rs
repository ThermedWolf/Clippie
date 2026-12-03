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
use std::sync::{Mutex, MutexGuard};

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
pub fn apply_hover_state(app: &AppHandle, hovering: bool) -> Result<(), String> {
    transition_overlay_to(app, overlay_state_for_hover(hovering))
}

/// Moves the overlay window to `target` (resizing it) and notifies the
/// frontend. Identical target states are ignored so hover chatter does not
/// spam resizes or events. Serialized against every other transition by
/// [`transition_locked`] so geometry and tracked state never disagree.
pub fn transition_overlay_to(app: &AppHandle, target: OverlayState) -> Result<(), String> {
    transition_locked(&AppOverlayHost(app), target)
}

/// The app-specific halves of one transition. Behind a trait so the ordering
/// and locking rules are unit-testable without a running Tauri app.
trait OverlayTransitionHost {
    /// Presentation state the daemon currently tracks.
    fn tracked_state(&self) -> OverlayState;
    /// Resizes the overlay window (compositor-side on Wayland).
    fn resize(&self, target: OverlayState) -> Result<(), String>;
    /// Records `target` as the tracked state.
    fn record(&self, target: OverlayState);
    /// Pushes [`OVERLAY_STATE_EVENT`] to the frontend.
    fn emit(&self, target: OverlayState) -> Result<(), String>;
}

/// [`OverlayTransitionHost`] backed by a live Tauri app.
struct AppOverlayHost<'a>(&'a AppHandle);

impl OverlayTransitionHost for AppOverlayHost<'_> {
    fn tracked_state(&self) -> OverlayState {
        current_overlay_state(self.0)
    }

    fn resize(&self, target: OverlayState) -> Result<(), String> {
        set_overlay_window_size(self.0, target)
    }

    fn record(&self, target: OverlayState) {
        track_overlay_state(self.0, target);
    }

    fn emit(&self, target: OverlayState) -> Result<(), String> {
        self.0
            .emit(OVERLAY_STATE_EVENT, OverlayStatePayload::from(target))
            .map_err(|error| error.to_string())
    }
}

/// Serializes whole transitions. A hover report and a control-thread reveal
/// can land within the ~30 ms a `hyprctl` round trip takes; without
/// serialization their resize+move chunks and state-cell writes interleave,
/// so the window briefly sits at one state's geometry while the tracked
/// state (and the frontend) says another. Holding this across
/// read-state → resize → record → emit makes each transition atomic with
/// respect to every other one.
static OVERLAY_TRANSITION_LOCK: Mutex<()> = Mutex::new(());

fn overlay_transition_lock() -> MutexGuard<'static, ()> {
    // A panicking transition must not wedge every later one: recover the
    // guard instead of propagating the poison.
    OVERLAY_TRANSITION_LOCK
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner())
}

/// Runs one transition end to end under [`overlay_transition_lock`]: skip
/// no-ops, leave the state untouched when the resize fails (so a later
/// transition retries), and emit only on a real change. A failed resize is
/// returned as `Err(reason)` — the frontend reports hover optimistically and
/// reverts it on this rejection, so a swallowed failure would leave it
/// rendering expanded content inside the strip. Behavior shared by
/// hover, pin and reveal, and by the tests.
fn transition_locked(host: &impl OverlayTransitionHost, target: OverlayState) -> Result<(), String> {
    let _guard = overlay_transition_lock();
    if host.tracked_state() == target {
        return Ok(());
    }
    if let Err(error) = host.resize(target) {
        let reason = format!("could not resize bar to {target:?}: {error}");
        eprintln!("[clippie:overlay] {reason}");
        return Err(reason);
    }
    host.record(target);
    if let Err(error) = host.emit(target) {
        eprintln!("[clippie:overlay] could not notify frontend of state change: {error}");
    }
    eprintln!("[clippie:overlay] state → {target:?}");
    Ok(())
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
/// Rejects with the transition failure so the frontend's optimistic hover can
/// be reverted when the core could not resize the bar.
#[tauri::command]
pub fn set_overlay_hover(app: AppHandle, hovering: bool) -> Result<(), String> {
    apply_hover_state(&app, hovering)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::time::Duration;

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

    /// Host that records the exact order of transition steps and can be
    /// told to fail the resize, so the shared transition logic can be
    /// exercised without a Tauri app or a compositor.
    struct RecordingHost {
        state: Mutex<(OverlayState, Vec<String>)>,
        resize_fails: bool,
        /// Stands in for the ~30 ms a hyprctl round trip takes, widening the
        /// window in which two transitions could interleave.
        resize_delay: Duration,
    }

    impl RecordingHost {
        fn new() -> Self {
            RecordingHost {
                state: Mutex::new((OverlayState::Collapsed, Vec::new())),
                resize_fails: false,
                resize_delay: Duration::ZERO,
            }
        }

        fn failing() -> Self {
            RecordingHost {
                resize_fails: true,
                ..RecordingHost::new()
            }
        }

        fn with_resize_delay(millis: u64) -> Self {
            RecordingHost {
                resize_delay: Duration::from_millis(millis),
                ..RecordingHost::new()
            }
        }

        fn log(&self) -> Vec<String> {
            self.state.lock().expect("test host state").1.clone()
        }

        fn tracked(&self) -> OverlayState {
            self.state.lock().expect("test host state").0
        }
    }

    impl OverlayTransitionHost for RecordingHost {
        fn tracked_state(&self) -> OverlayState {
            self.tracked()
        }

        fn resize(&self, target: OverlayState) -> Result<(), String> {
            self.state
                .lock()
                .expect("test host state")
                .1
                .push(format!("resize:{target:?}"));
            std::thread::sleep(self.resize_delay);
            if self.resize_fails {
                return Err("simulated hyprctl deadline".into());
            }
            Ok(())
        }

        fn record(&self, target: OverlayState) {
            let mut state = self.state.lock().expect("test host state");
            state.0 = target;
            state.1.push(format!("record:{target:?}"));
        }

        fn emit(&self, target: OverlayState) -> Result<(), String> {
            self.state
                .lock()
                .expect("test host state")
                .1
                .push(format!("emit:{target:?}"));
            Ok(())
        }
    }

    /// Step kind + state of one log entry, e.g. "resize:Expanded".
    fn step(entry: &str) -> (String, String) {
        let (kind, state) = entry.split_once(':').expect("step is `kind:State`");
        (kind.into(), state.into())
    }

    #[test]
    fn concurrent_transitions_stay_atomic_and_consistent() {
        // Hover (expand) and a control-thread reveal (collapse) racing: both
        // must run to completion before the other starts, and the tracked
        // state must match the geometry the last finished transition set.
        // Either racer can win: the loser either executes its opposite
        // transition (six steps) or is skipped as a no-op because the winner
        // already reached its target — possible only for Collapsed, which is
        // the host's default state.
        let host = RecordingHost::with_resize_delay(5);
        std::thread::scope(|scope| {
            let expander = scope.spawn(|| transition_locked(&host, OverlayState::Expanded));
            let collapser = scope.spawn(|| transition_locked(&host, OverlayState::Collapsed));
            // Neither racer's resize fails here, so whichever way the race
            // resolves — real transition or no-op skip — both report success.
            assert!(
                expander.join().expect("hover racer panicked").is_ok(),
                "a racer that ran its transition reports success"
            );
            assert!(
                collapser.join().expect("reveal racer panicked").is_ok(),
                "a racer that ran its transition or was skipped reports success"
            );
        });

        let log = host.log();
        assert!(
            log.len() == 3 || log.len() == 6,
            "one whole transition when the racer to the default state no-ops, else two: {log:?}"
        );

        // Each group of three steps is one internally consistent transition:
        // resize → record → emit, every step naming the same state, with no
        // step of the other transition ever interleaved (the lock serializes
        // them).
        for group in log.chunks(3) {
            let (kind, state) = step(&group[0]);
            assert_eq!(kind, "resize", "every transition starts with its resize: {log:?}");
            assert_eq!(
                group,
                [
                    format!("resize:{state}"),
                    format!("record:{state}"),
                    format!("emit:{state}")
                ],
                "a transition's resize → record → emit ran without another interleaving"
            );
        }

        // The tracked state always follows the transition that completed
        // last, whichever racer won the lock first.
        let last = log.len() - 3;
        assert_eq!(
            format!("{:?}", host.tracked()),
            step(&log[last]).1,
            "tracked state must agree with the last completed transition: {log:?}"
        );

        if log.len() == 6 {
            assert_ne!(
                step(&log[0]).1,
                step(&log[3]).1,
                "when both ran they must have raced opposite targets: {log:?}"
            );
        } else {
            assert_eq!(
                step(&log[0]).1,
                format!("{:?}", OverlayState::Expanded),
                "a skipped racer can only be the one to the default (Collapsed) state: {log:?}"
            );
        }
    }

    #[test]
    fn repeated_identical_transitions_are_skipped() {
        let host = RecordingHost::new();
        let changed = transition_locked(&host, OverlayState::Expanded);
        let skipped = transition_locked(&host, OverlayState::Expanded);

        assert_eq!(host.log().len(), 3, "only the real change resizes and emits");
        assert_eq!(host.tracked(), OverlayState::Expanded);
        assert!(changed.is_ok(), "a real transition succeeds: {changed:?}");
        assert!(skipped.is_ok(), "the skipped no-op still reports success: {skipped:?}");
    }

    #[test]
    fn failed_resize_leaves_state_and_emits_nothing() {
        let host = RecordingHost::failing();
        let result = transition_locked(&host, OverlayState::Expanded);

        assert!(
            host.log().iter().all(|entry| !entry.starts_with("record:") && !entry.starts_with("emit:")),
            "a failed resize must not record or emit: {:?}",
            host.log()
        );
        assert_eq!(
            host.tracked(),
            OverlayState::Collapsed,
            "state must stay put so the next transition retries"
        );
        // The reason must reach the caller: the frontend reverts its
        // optimistic hover exactly on this rejection.
        let error = result.expect_err("a failed resize must surface to the caller");
        assert!(
            error.contains("simulated hyprctl deadline"),
            "the failure reason reaches the caller: {error}"
        );
    }
}
