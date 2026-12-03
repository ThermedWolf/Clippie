//! Hyprland platform integration: runtime window-rule injection for the bar.
//!
//! On Hyprland (user's daily driver, 0.56+ Lua config) an app cannot position
//! or decorate its own toplevel, so the compositor must be told to float, pin,
//! undecorate and dock the bar. Instead of shipping a config snippet the user
//! has to install, the daemon injects the rules itself at startup via
//! `hyprctl eval 'hl.window_rule({...})'` — the bar works on a stock Omarchy
//! without touching `~/.config/hypr`. `assets/hyprland/clippie-windowrules.lua`
//! remains the manual-install alternative with the same rules.
//!
//! Verified shapes on Hyprland 0.56.2 (see the runtime-injection doc in
//! `~/Documents/Documentaties/general/omarchy/`):
//! - `hyprctl keyword windowrulev2 …` is dead ("non-legacy parsers"); the Lua
//!   API `hl.window_rule` is the only working rule channel.
//! - Decoration keys are `border_size = 0`, `rounding = 0`, `no_shadow = true`
//!   (`shadow = false` is NOT a field — the field is rejected by name).
//! - Rules only match when a window maps; injecting after map has no effect,
//!   so injection happens during daemon startup, before the webview maps.
//! - Duplicates are harmless: identical rules re-injected on daemon restart
//!   (dev loop) re-apply the same state; there is no rule-unbind API.
//! - `hyprctl dispatch` no longer parses on 0.56.2; every dispatcher goes
//!   through `hyprctl eval 'hl.dispatch(hl.dsp.…(args))'` — constructing a
//!   dispatcher without `hl.dispatch(...)` is a no-op.
//! - Client-side GTK resizes never take effect on a mapped Wayland toplevel
//!   (plain `gtk_window_resize`, resizable-toggling and `set_size_request`
//!   were all probed — none move the compositor), but the compositor CAN
//!   resize the window: `hl.dsp.window.resize({ x, y, window = "class:…" })`
//!   applies to floating windows provided the GTK window is marked resizable
//!   (non-resizable toplevels ack every configure with their fixed size).
//! - That resize is center-anchored, so it must be paired with
//!   `hl.dsp.window.move({ x, y, window = … })` (absolute, integers only —
//!   expressions are rejected) to keep the docked edge flush.

use std::io::Read;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

use serde_json::Value;

use crate::overlay_state::OverlayState;

/// Window class the compositor matches the bar by (productName in
/// `tauri.conf.json`).
const WINDOW_CLASS: &str = "clippie";

/// Dock position of the bar. Top is the current product default; bottom /
/// left / right arrive with the settings window — they are one parameter
/// away, both here (rule expressions) and in the frontend layout.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BarPosition {
    Top,
    // Deliberately unused until the settings window ships; kept so the
    // position stays a single parameter, not a rewrite.
    #[allow(dead_code)]
    Bottom,
    #[allow(dead_code)]
    Left,
    #[allow(dead_code)]
    Right,
}

/// The position the bar docks to until the settings window exists.
pub const DEFAULT_BAR_POSITION: BarPosition = BarPosition::Top;

impl BarPosition {
    /// Monitor-relative `move` rule expressions (x, y) that dock the window
    /// to this edge, centered along it, `reserved` px off the edge.
    /// `reserved` is the monitor's exclusive-zone size on the docked side
    /// (e.g. the Omarchy bar reserves 26 px at the top), so the strip docks
    /// BELOW an existing panel — pointer input over a panel's exclusive zone
    /// belongs to the panel, and a strip docked at y=0 can never receive
    /// hover there (verified on Hyprland 0.56.2 + Omarchy quickshell bar).
    /// Hyprland evaluates these monitor-local expressions at map time, so
    /// they are scale-proof.
    fn move_expression(self, reserved: i32) -> (String, String) {
        match self {
            BarPosition::Top => (
                "(monitor_w - window_w) / 2".into(),
                reserved.to_string(),
            ),
            BarPosition::Bottom => (
                "(monitor_w - window_w) / 2".into(),
                format!("monitor_h - window_h - {reserved}"),
            ),
            BarPosition::Left => (
                reserved.to_string(),
                "(monitor_h - window_h) / 2".into(),
            ),
            BarPosition::Right => (
                format!("monitor_w - window_w - {reserved}"),
                "(monitor_h - window_h) / 2".into(),
            ),
        }
    }

    /// Index into a monitor's `reserved` array (`[left, top, right, bottom]`,
    /// verified against `hyprctl -j monitors` with the Omarchy top bar
    /// reserving 26 px: `reserved[1] == 26`).
    fn reserved_index(self) -> usize {
        match self {
            BarPosition::Top => 1,
            BarPosition::Right => 2,
            BarPosition::Bottom => 3,
            BarPosition::Left => 0,
        }
    }
}

/// True when this process runs inside a Hyprland session (the env var is set
/// for every client the compositor spawns, including dev terminals).
pub fn is_hyprland_session() -> bool {
    std::env::var_os("HYPRLAND_INSTANCE_SIGNATURE")
        .map(|signature| !signature.is_empty())
        .unwrap_or(false)
}

/// Builds the `hl.window_rule({...})` Lua call that docks the bar. Pure, so
/// the exact bytes pushed into the compositor are unit-testable.
fn window_rule_lua(class: &str, position: BarPosition, reserved: i32) -> String {
    let collapsed = OverlayState::Collapsed.window_size();
    let (move_x, move_y) = position.move_expression(reserved);
    format!(
        "hl.window_rule({{ match = {{ class = \"^({class})$\" }}, \
         float = true, pin = true, \
         border_size = 0, rounding = 0, no_shadow = true, \
         size = {{ {width}, {height} }}, \
         move = {{ \"{move_x}\", \"{move_y}\" }} }})",
        width = collapsed.width as i32,
        height = collapsed.height as i32,
    )
}

/// Runs `hyprctl` with the daemon's inherited session environment, bounded
/// by `timeout`: `Ok(stdout)` on success, `Err(reason)` when the binary is
/// missing, hangs, or exits unsuccessfully. Bounded because this runs inline
/// in daemon setup — a wedged compositor socket must delay startup by at
/// most the timeout, never hang it.
fn hyprctl(args: &[&str], timeout: Duration) -> Result<String, String> {
    let spawned = Command::new("hyprctl")
        .args(args)
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn();
    let mut child = spawned.map_err(|error| format!("could not spawn hyprctl: {error}"))?;

    let deadline = Instant::now() + timeout;
    let status = loop {
        match child.try_wait() {
            Ok(Some(status)) => break Ok(status),
            Ok(None) if Instant::now() >= deadline => {
                let _ = child.kill();
                break Err(format!("hyprctl did not answer within {timeout:?}"));
            }
            Ok(None) => std::thread::sleep(Duration::from_millis(2)),
            Err(error) => break Err(format!("could not wait for hyprctl: {error}")),
        }
    };
    let status = status?;

    // Answers are a few bytes ("ok", a short JSON); reading after exit
    // cannot deadlock on a full pipe.
    let mut stdout = Vec::new();
    let mut stderr = Vec::new();
    let mut read_output = || -> std::io::Result<()> {
        child.stdout.take().ok_or_else(|| std::io::Error::other("no stdout"))?.read_to_end(&mut stdout)?;
        child.stderr.take().ok_or_else(|| std::io::Error::other("no stderr"))?.read_to_end(&mut stderr)?;
        Ok(())
    };
    read_output().map_err(|error| format!("could not read hyprctl output: {error}"))?;
    if !status.success() {
        return Err(format!(
            "hyprctl {} failed: {}",
            args.first().unwrap_or(&"?"),
            String::from_utf8_lossy(&stderr).trim()
        ));
    }
    Ok(String::from_utf8_lossy(&stdout).into_owned())
}

/// Generous ceiling for a healthy local `hyprctl` round trip (typically
/// well under 10 ms); two calls bound the worst-case startup stall to 2 s.
const HYPRCTL_TIMEOUT: Duration = Duration::from_secs(1);

/// Injects the bar window rules into the running compositor. Runs
/// synchronously during daemon setup, which is guaranteed to precede the
/// window's first map (rules only match at map time — a side thread lost
/// that race on warm restarts, leaving the window compositor-placed).
pub fn inject_bar_window_rules() -> Result<(), String> {
    if !is_hyprland_session() {
        return Err("not a Hyprland session (HYPRLAND_INSTANCE_SIGNATURE unset)".into());
    }
    // Sanity check beyond the env var: proves hyprctl exists, is reachable
    // and answers for this compositor instance.
    if let Err(reason) = hyprctl(&["version"], HYPRCTL_TIMEOUT) {
        return Err(format!("hyprctl did not answer: {reason}"));
    }

    let reserved = match reserved_edge_px(DEFAULT_BAR_POSITION) {
        Ok(px) => px,
        Err(error) => {
            // A missing exclusive zone degrades to a flush dock; the daemon
            // re-asserts the dock position on every state change anyway.
            eprintln!("[clippie:hyprland] could not read exclusive zone, docking flush: {error}");
            0
        }
    };
    let rule = window_rule_lua(WINDOW_CLASS, DEFAULT_BAR_POSITION, reserved);
    hyprctl(&["eval", &rule], HYPRCTL_TIMEOUT).map(|_| ())?;
    eprintln!(
        "[clippie:hyprland] bar window rules injected (float, pin, undecorated, top-center, y={reserved})"
    );
    Ok(())
}

/// Builds one `hyprctl eval` chunk that resizes the bar to `width`×`height`
/// and re-docks its top-left corner to (`x`, `y`). Both dispatchers target the
/// window by class, so the compositor's focus state is irrelevant. Pure, so
/// the exact bytes pushed into the compositor are unit-testable.
fn resize_and_dock_lua(class: &str, width: i32, height: i32, x: i32, y: i32) -> String {
    format!(
        "hl.dispatch(hl.dsp.window.resize({{ x = {width}, y = {height}, \
         window = \"class:{class}\" }})) \
         hl.dispatch(hl.dsp.window.move({{ x = {x}, y = {y}, \
         window = \"class:{class}\" }}))"
    )
}

/// Geometry of one monitor, in logical px. `hyprctl -j monitors` reports
/// `x`, `y` and `reserved` in logical coordinates but `width`/`height` in
/// physical ones (verified on 0.56.2: eDP-1 reports 2880x1800 at scale 2
/// while windows live in the 1440x900 space) — `bar_monitor` divides by
/// `scale` before storing.
#[derive(Debug, Clone, Copy, PartialEq)]
struct MonitorGeometry {
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    /// Exclusive zones as `[left, top, right, bottom]` — px other surfaces
    /// (panels, docks) have reserved on each edge of this monitor.
    reserved: [i32; 4],
}

/// Parses one monitor entry from `hyprctl -j monitors`, converting the
/// physical `width`/`height` to logical px. Pure and unit-tested.
fn parse_monitor(monitor: &Value) -> Option<MonitorGeometry> {
    let number = |name: &str| monitor.get(name).and_then(Value::as_i64).map(|v| v as i32);
    let reserved = monitor.get("reserved").and_then(Value::as_array)?;
    if reserved.len() != 4 {
        return None;
    }
    let reserved = reserved.iter().map(Value::as_i64).collect::<Option<Vec<_>>>()?;
    // Physical → logical px; a missing or zero scale degrades to 1.
    let scale = monitor.get("scale").and_then(Value::as_f64).unwrap_or(1.0);
    let scale = if scale > 0.0 { scale } else { 1.0 };
    let to_logical = |physical: i32| (physical as f64 / scale).round() as i32;
    Some(MonitorGeometry {
        x: number("x")?,
        y: number("y")?,
        width: to_logical(number("width")?),
        height: to_logical(number("height")?),
        reserved: reserved.iter().map(|v| *v as i32).collect::<Vec<_>>().try_into().ok()?,
    })
}

/// Reads the monitor the bar docks to. Prefers the monitor that hosts the
/// bar window (the window rule docked it there); falls back to the focused
/// monitor when the window is not mapped yet, then to the first monitor.
fn bar_monitor() -> Result<MonitorGeometry, String> {
    let monitors_stdout = hyprctl(&["-j", "monitors"], HYPRCTL_TIMEOUT)?;
    let monitors: Value = serde_json::from_str(monitors_stdout.trim())
        .map_err(|error| format!("could not parse hyprctl monitors output: {error}"))?;
    let monitors = monitors
        .as_array()
        .ok_or("monitors output is not a list")?;

    // The bar window's host monitor, by the clients-list monitor id.
    let bar_monitor_id: Option<i64> = hyprctl(&["-j", "clients"], HYPRCTL_TIMEOUT)
        .ok()
        .and_then(|stdout| serde_json::from_str::<Value>(stdout.trim()).ok())
        .and_then(|clients| {
            clients.as_array()?.iter().find_map(|client| {
                (client.get("class").and_then(Value::as_str) == Some(WINDOW_CLASS))
                    .then(|| client.get("monitor").and_then(Value::as_i64))?
            })
        });
    let by_id = bar_monitor_id.and_then(|id| {
        monitors
            .iter()
            .find(|monitor| monitor.get("id").and_then(Value::as_i64) == Some(id))
            .and_then(parse_monitor)
    });
    let focused = monitors
        .iter()
        .find(|monitor| monitor.get("focused").and_then(Value::as_bool) == Some(true))
        .and_then(parse_monitor);
    let first = monitors.iter().find_map(parse_monitor);

    by_id
        .or(focused)
        .or(first)
        .ok_or_else(|| "no usable monitor in hyprctl monitors output".into())
}

/// Exclusive-zone size in px on the docked side of the bar's monitor.
/// Best-effort: an unreadable zone degrades to 0 (flush dock).
fn reserved_edge_px(position: BarPosition) -> Result<i32, String> {
    let monitor = bar_monitor()?;
    Ok(monitor.reserved[position.reserved_index()])
}

/// Computes the bar's top-left corner for `position`: centered along the
/// docked edge of `monitor`, `reserved` px off the screen edge (below a
/// panel's exclusive zone). Pure and unit-tested. The result fully
/// re-asserts the dock, so it also heals a strip that was dragged away.
fn dock_anchor(
    position: BarPosition,
    new_size: (f64, f64),
    monitor: &MonitorGeometry,
) -> (i32, i32) {
    let (new_w, new_h) = new_size;
    let half = |total: i32, size: f64| ((total as f64 - size) / 2.0).round() as i32;
    let (x, y) = match position {
        BarPosition::Top => (
            monitor.x + half(monitor.width, new_w),
            monitor.y + monitor.reserved[1],
        ),
        BarPosition::Bottom => (
            monitor.x + half(monitor.width, new_w),
            monitor.y + monitor.height - monitor.reserved[3] - new_h.round() as i32,
        ),
        BarPosition::Left => (
            monitor.x + monitor.reserved[0],
            monitor.y + half(monitor.height, new_h),
        ),
        BarPosition::Right => (
            monitor.x + monitor.width - monitor.reserved[2] - new_w.round() as i32,
            monitor.y + half(monitor.height, new_h),
        ),
    };
    (x, y)
}

/// Resizes the bar window to `target`'s size through the compositor and
/// re-docks it to `position` (below the monitor's exclusive zone on that
/// side). This is the only resize channel that works on Wayland (see the
/// module docs): the GTK client refuses its own resizes once mapped, and a
/// plain dispatcher resize is center-anchored — the paired move re-asserts
/// the exact dock position after it.
pub fn resize_bar_window(target: OverlayState, position: BarPosition) -> Result<(), String> {
    if !is_hyprland_session() {
        return Err("not a Hyprland session (HYPRLAND_INSTANCE_SIGNATURE unset)".into());
    }
    let monitor = bar_monitor()?;
    let new_size = target.window_size();
    let (x, y) = dock_anchor(position, (new_size.width, new_size.height), &monitor);
    let lua = resize_and_dock_lua(
        WINDOW_CLASS,
        new_size.width as i32,
        new_size.height as i32,
        x,
        y,
    );
    hyprctl(&["eval", &lua], HYPRCTL_TIMEOUT).map(|_| ())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::overlay_state::{
        OVERLAY_HEIGHT_COLLAPSED, OVERLAY_HEIGHT_EXPANDED, OVERLAY_WIDTH,
    };

    /// Shape-checked against a real `hyprctl -j monitors` entry (this
    /// machine: eDP-1, scale 2, Omarchy top bar reserving 26 px).
    fn sample_monitor() -> MonitorGeometry {
        MonitorGeometry {
            x: 0,
            y: 0,
            width: 1440,
            height: 900,
            reserved: [0, 26, 0, 0],
        }
    }

    #[test]
    fn top_rule_docks_below_the_exclusive_zone() {
        let rule = window_rule_lua("clippie", BarPosition::Top, 26);
        assert!(rule.contains("float = true"), "bar must float: {rule}");
        assert!(rule.contains("pin = true"), "bar must be pinned (all workspaces): {rule}");
        assert!(rule.contains("border_size = 0"), "no compositor border: {rule}");
        assert!(rule.contains("rounding = 0"), "no compositor rounding: {rule}");
        assert!(rule.contains("no_shadow = true"), "no compositor shadow: {rule}");
        assert!(rule.contains("class = \"^(clippie)$\""), "matches the app class: {rule}");
        // Collapsed strip size, kept in sync with overlay_state constants.
        assert!(rule.contains("size = { 420, 10 }"), "strip size at map: {rule}");
        // Monitor-relative centering with y below the panel's exclusive zone.
        assert!(
            rule.contains("move = { \"(monitor_w - window_w) / 2\", \"26\" }"),
            "top-center dock below the panel: {rule}"
        );
    }

    #[test]
    fn side_positions_dock_to_their_edge_offset_by_the_zone() {
        let left = window_rule_lua("clippie", BarPosition::Left, 0);
        assert!(left.contains("move = { \"0\", \"(monitor_h - window_h) / 2\" }"), "{left}");

        let bottom = window_rule_lua("clippie", BarPosition::Bottom, 12);
        assert!(
            bottom.contains("move = { \"(monitor_w - window_w) / 2\", \"monitor_h - window_h - 12\" }"),
            "{bottom}"
        );

        let right = window_rule_lua("clippie", BarPosition::Right, 30);
        assert!(
            right.contains("move = { \"monitor_w - window_w - 30\", \"(monitor_h - window_h) / 2\" }"),
            "{right}"
        );
    }

    #[test]
    fn rule_matches_the_collapsed_state_dimensions() {
        let collapsed = OverlayState::Collapsed.window_size();
        assert_eq!(collapsed.width, OVERLAY_WIDTH);
        assert_eq!(collapsed.height, OVERLAY_HEIGHT_COLLAPSED);
        assert_eq!(collapsed.height as i32, 10);
    }

    #[test]
    fn top_is_the_default_position() {
        assert_eq!(DEFAULT_BAR_POSITION, BarPosition::Top);
    }

    #[test]
    fn resize_chunk_targets_the_window_by_class_and_moves_it_back() {
        let lua = resize_and_dock_lua("clippie", 420, 56, 510, 26);
        assert!(
            lua.contains("hl.dsp.window.resize({ x = 420, y = 56, window = \"class:clippie\" })"),
            "must resize by class: {lua}"
        );
        assert!(
            lua.contains("hl.dsp.window.move({ x = 510, y = 26, window = \"class:clippie\" })"),
            "must re-dock by class: {lua}"
        );
        // Both dispatchers must be wrapped in hl.dispatch — bare construction
        // is a verified no-op on 0.56.2.
        assert_eq!(lua.matches("hl.dispatch(").count(), 2, "{lua}");
    }

    #[test]
    fn top_anchor_is_centered_below_the_exclusive_zone() {
        // Omarchy's bar reserves 26 px: the strip docks at y=26, centered.
        let (x, y) = dock_anchor(
            BarPosition::Top,
            (420.0, 10.0),
            &sample_monitor(),
        );
        assert_eq!((x, y), (510, 26));

        // The expanded bar keeps the same center and the same dock edge.
        let (x, y) = dock_anchor(
            BarPosition::Top,
            (420.0, 56.0),
            &sample_monitor(),
        );
        assert_eq!((x, y), (510, 26));
    }

    #[test]
    fn zero_zone_docks_flush_to_the_edge() {
        let mut monitor = sample_monitor();
        monitor.reserved = [0, 0, 0, 0];
        let (x, y) = dock_anchor(BarPosition::Top, (420.0, 10.0), &monitor);
        assert_eq!((x, y), (510, 0), "no panel → flush against the top edge");
    }

    #[test]
    fn other_docks_center_along_and_offset_across_their_edge() {
        let mut monitor = sample_monitor();
        monitor.reserved = [40, 0, 40, 30];

        // Bottom: bottom edge sits 30 px above the screen bottom.
        let (x, y) = dock_anchor(BarPosition::Bottom, (420.0, 56.0), &monitor);
        assert_eq!((x, y), (510, 814), "900 - 30 - 56");

        // Left: x offset by the 40 px zone, vertically centered.
        let (x, y) = dock_anchor(BarPosition::Left, (10.0, 420.0), &monitor);
        assert_eq!((x, y), (40, 240));

        // Right: right edge 40 px inside the screen right edge.
        let (x, y) = dock_anchor(BarPosition::Right, (56.0, 420.0), &monitor);
        assert_eq!((x, y), (1344, 240), "1440 - 40 - 56");
    }

    #[test]
    fn monitor_parses_from_a_real_monitors_entry() {
        // Subset of the real eDP-1 entry on this machine: width/height are
        // PHYSICAL px (2880x1800 at scale 2) while x/y/reserved are logical.
        let stdout = r#"[{"id": 0, "name": "eDP-1", "x": 0, "y": 0,
            "width": 2880, "height": 1800, "scale": 2,
            "reserved": [0, 26, 0, 0], "focused": true}]"#;
        let monitors: serde_json::Value = serde_json::from_str(stdout).unwrap();
        let parsed = monitors
            .as_array()
            .unwrap()
            .iter()
            .find_map(parse_monitor)
            .expect("real monitor entry must parse");
        assert_eq!(parsed, sample_monitor(), "width/height must be logical");
    }

    #[test]
    fn monitor_parse_degrades_to_scale_one_without_a_scale_field() {
        let stdout = r#"{"x": -1920, "y": 0, "width": 1920, "height": 1080,
            "reserved": [0, 0, 0, 0]}"#;
        let monitor: serde_json::Value = serde_json::from_str(stdout).unwrap();
        let parsed = parse_monitor(&monitor).expect("entry without scale must parse");
        assert_eq!(parsed.width, 1920);
        assert_eq!(parsed.height, 1080);
    }

    #[test]
    fn resize_constants_match_the_window_rule() {
        assert_eq!(OVERLAY_WIDTH, 420.0);
        assert_eq!(OVERLAY_HEIGHT_COLLAPSED, 10.0);
        assert_eq!(OVERLAY_HEIGHT_EXPANDED, 56.0);
    }
}
