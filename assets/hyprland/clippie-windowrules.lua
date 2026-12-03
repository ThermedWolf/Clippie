-- Clippie — Hyprland window rules for the overlay bar
--
-- Pins the Clippie overlay bar (app_id/class "clippie") as a floating,
-- pinned, undecorated bar docked to the top-center of the monitor, below
-- the exclusive zone of any top panel. The bar's default visible state is
-- a 420x10 strip that expands to 420x56 while the pointer hovers it; the
-- app resizes itself at runtime, so the rule only pins the initial (strip)
-- map size.
--
-- Why not flush at y=0: pointer input over a panel's exclusive zone belongs
-- to the panel. With Omarchy's quickshell top bar (26 px reserved) a strip
-- docked at y=0 can never receive hover events — verified on Hyprland
-- 0.56.2 — so the daemon docks at the monitor's reserved-top instead
-- (read live from `hyprctl -j monitors`). In this static snippet you must
-- set that offset by hand; see Y_OFFSET below.
--
-- NOTE: the daemon injects these rules itself at startup (hyprctl eval) —
-- with the daemon running you normally do NOT need this file. This snippet
-- is the manual-install alternative (e.g. to have the rules survive a
-- `hyprctl reload`, which drops daemon-injected runtime rules).
--
-- Under Wayland an app cannot position its own toplevel window, so the
-- compositor must do it — these rules are the Hyprland half of the
-- placement story (the Rust side only covers compositors that do honor
-- client positions, e.g. X11).
--
-- Written for Hyprland >= 0.56, where window rules are declared through the
-- Lua config API (hl.window_rule); the classic `windowrulev2 = ...` line
-- syntax no longer parses there.
--
-- How to install (Omarchy keeps Hyprland config under ~/.config/hypr/):
--   1. Copy this file into ~/.config/hypr/clippie-windowrules.lua
--   2. Load it from your config, e.g. add to ~/.config/hypr/hyprland.lua:
--          require("hypr.clippie-windowrules")
--   3. Reload the config (`hyprctl reload` or Omarchy's reload bind).

-- Height reserved by a top panel on this monitor, in px (see above).
local Y_OFFSET = 26

hl.window_rule({
  match = { class = "^(clippie)$" },
  float = true,
  pin = true, -- visible on every workspace
  border_size = 0, -- no compositor border
  rounding = 0, -- no compositor rounding
  no_shadow = true, -- no compositor shadow (field verified on 0.56.2)
  size = { 420, 10 }, -- collapsed strip; the app expands itself on hover
  -- Y_OFFSET: height reserved by a top panel on this monitor (Omarchy's
  -- quickshell bar: 26; no panel: 0). Monitor-local, evaluated at map time.
  -- Horizontal centering is an expression, so it survives monitor changes.
  move = { "(monitor_w - window_w) / 2", Y_OFFSET },
})
