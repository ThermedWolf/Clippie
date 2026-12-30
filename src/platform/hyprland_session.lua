if clippie then clippie.stop() end

-- Runs inside Hyprland, added by hyprland_shortcuts.cpp and gone after a config
-- reload. It must not start with a comment: hyprctl reads "--" as a flag.
clippie = { binds = {}, subscriptions = {}, arrows = {} }

local key_names = {
  CTRL = { "Control_L", "Control_R" },
  -- Alt turns into Meta while Shift is down.
  ALT = { "Alt_L", "Alt_R", "Meta_L", "Meta_R" },
  SHIFT = { "Shift_L", "Shift_R" },
  SUPER = { "Super_L", "Super_R" },
}

-- Those keys by keycode, with Caps Lock, which many use as Ctrl.
local modifier_codes = {
  [37] = true, [105] = true, [64] = true, [108] = true, [50] = true, [62] = true, [133] = true, [134] = true,
  [204] = true, [205] = true, [206] = true, [66] = true,
}

-- By side, since Alt can go down as Alt_L and come up as Meta_L.
local function place_of(modifier, key)
  return modifier .. key:sub(-2)
end

local drag_start
-- The modifiers told to a terminal for the drag that is going on now.
local drag_modifiers

-- Pixels before a drag without the keys counts as one. A click selects nothing.
local shortest_drag = 8
-- How often to look whether a press became a drag, and how many times.
local drag_check_ms, drag_checks = 50, 200

-- The modifier each key that is down now stands for, and what goes on while exactly the shortcut
-- keys, or those for sharing, are held. Each hold is a table of its own, so a late timer can tell that
-- it belongs to an earlier one.
local pressed = {}
local hold

-- These start a new selection on Shift. Others extend the previous one.
local selects_with_shift = { "foot", "kitty", "alacritty" }

local function send(message)
  hl.dispatch(hl.dsp.event("clippie:" .. message))
end

local function has_moved(from, to, distance)
  return math.max(math.abs(to.x - from.x), math.abs(to.y - from.y)) >= distance
end

-- Hyprland reports no pointer movement, so this looks for it while the button is
-- down, until the press counts as a drag.
local function watch_drag(from, checks)
  hl.timer(function()
    if not rawequal(drag_start, from) then return end
    local now = hl.get_cursor_pos()
    if now and has_moved(from, now, shortest_drag) then
      send("drag-move")
    elseif checks > 1 then
      watch_drag(from, checks - 1)
    end
  end, { timeout = drag_check_ms, type = "oneshot" })
end

-- Without a window it goes to whatever is under the pointer.
local function send_button(state)
  hl.dispatch(hl.dsp.send_key_state({ mods = drag_modifiers, key = "mouse:272", state = state }))
end

-- Where the text will go, as " x y width height". Zeros mean there is no window.
local function active_area()
  local window = hl.get_active_window()
  if not window then return " 0 0 0 0" end
  return string.format(" %d %d %d %d", window.at.x // 1, window.at.y // 1, window.size.x // 1, window.size.y // 1)
end

local function end_hold()
  if not hold then return end
  if hold.keys then hold.keys:remove() end
  if hold.announced then send("release") end
  hold = nil
end

-- The timers run only while the user holds the keys. Hyprland reports no pointer
-- movement, so while the pop-up shows they look whether it has to make way.
local function watch_hold(this, options)
  local delay = this.announced and options.pointer_check_ms or options.hold_ms
  hl.timer(function()
    if hold ~= this then return end
    local now = hl.get_cursor_pos()
    local moved = not now or not this.from
      or math.max(math.abs(now.x - this.from.x), math.abs(now.y - this.from.y)) > options.pointer_slack
    if this.cancelled or moved then
      end_hold()
      return
    end
    if not this.announced then
      this.announced = true
      send("hold" .. active_area())
    end
    watch_hold(this, options)
  end, { timeout = delay, type = "oneshot" })
end

local function start_hold(options)
  local this = { from = hl.get_cursor_pos(), sharing = false }
  hold = this
  -- Any other key means the user knows what to press, or uses another shortcut.
  -- In a text field, an input method sends each key once more, also the modifier
  -- that began this hold. Real changes of those arrive through modifiers_changed.
  this.keys = hl.on("input.keyboard.key", function(code, _, state)
    if state == 1 and not modifier_codes[code] and not this.announced then this.cancelled = true end
  end)
  watch_hold(this, options)
end

-- Shows at once, and nothing is dragged with these keys, so there is no pointer to look at.
local function start_sharing()
  hold = { sharing = true, announced = true }
  send("share-hold" .. active_area())
end

-- Hyprland tells no release when the keyboard itself goes away, as the virtual
-- one of an input method does. Such a key would seem to stay down forever.
local function forget_missed_releases()
  for place, modifier in pairs(pressed) do
    local down = false
    for _, key in ipairs(key_names[modifier]) do
      if place_of(modifier, key) == place and hl.is_key_down(key) then down = true end
    end
    if not down then pressed[place] = nil end
  end
end

local function only_these_down(modifiers)
  local others = {}
  for _, modifier in pairs(pressed) do others[modifier] = true end
  for _, modifier in ipairs(modifiers) do
    if not others[modifier] then return false end
    others[modifier] = nil
  end
  return next(others) == nil
end

local function modifiers_changed(options)
  forget_missed_releases()
  local sharing = #options.share > 0 and only_these_down(options.share)
  local held = sharing or only_these_down(options.modifiers)
  if hold and not (held and hold.sharing == sharing) then end_hold() end
  if hold or not held then return end
  if sharing then start_sharing() else start_hold(options) end
end

function clippie.stop()
  end_hold()
  -- The binding that would let the button go is about to disappear.
  if drag_modifiers then send_button("up") end
  drag_modifiers = nil
  drag_start = nil
  for _, bind in ipairs(clippie.binds) do bind:unbind() end
  for _, subscription in ipairs(clippie.subscriptions) do subscription:remove() end
  clippie.binds, clippie.subscriptions, clippie.arrows = {}, {}, {}
end

-- The arrow keys belong to the bar only while the user hovers it, and only those
-- it can use: { Left = true, ... }.
function clippie.catch_arrows(used)
  for key, bind in pairs(clippie.arrows) do bind:set_enabled(used[key] == true) end
end

local function is_running(pid)
  local process = io.open("/proc/" .. pid .. "/stat")
  if process then process:close() end
  return process ~= nil
end

local function contains_any(text, names)
  for _, name in ipairs(names) do
    if text:find(name, 1, true) then return true end
  end
  return false
end

local function is_terminal(window, names)
  for _, tag in ipairs(type(window.tags) == "table" and window.tags or {}) do
    if tag == "terminal" or tag == "terminal*" then return true end
  end
  return contains_any((window.class or ""):lower(), names)
end

-- Terminals ignore a drag with Ctrl+Alt held. Shift also selects when a program
-- inside, such as tmux, uses the mouse itself.
local function modifiers_for(window, terminals)
  local class = window and (window.class or ""):lower() or ""
  local extends = contains_any(class, terminals) and not contains_any(class, selects_with_shift)
  return extends and "" or "SHIFT"
end

-- options.modifiers: the keys held for every shortcut
-- options.share: the keys held to share a copy with 1 to 9, or none
-- options.history, options.bar: the keys that open those, as { name = "Down", key = "code:116" }
-- options.taken: which of the keys (by name, digits, "mouse:272") are in use elsewhere,
--   with "plain Down" for an arrow key on its own and "share 1" for a digit that shares
-- options.pid: the process of Clippie
-- options.every_drag: whether dragging copies without the keys, too
-- options.terminals: parts of the names of terminals
-- options.hold_ms: how long the keys are held before Clippie shows what they do
-- options.pointer_slack: how many pixels the pointer may move meanwhile
-- options.pointer_check_ms: how often to look at the pointer after that
function clippie.start(options)
  local function with_held(modifiers, name, key, description, run, bind_options)
    if options.taken[name] then return end
    bind_options = bind_options or {}
    bind_options.description = "Clippie: " .. description
    local bind = hl.bind(table.concat(modifiers, " + ") .. " + " .. key, run, bind_options)
    table.insert(clippie.binds, bind)
    return bind
  end
  local function chord(...) return with_held(options.modifiers, ...) end

  -- These fire whatever else is held, and still let apps see the key.
  local function on_key(key, run, key_options)
    key_options.transparent, key_options.ignore_mods, key_options.non_consuming = true, true, true
    table.insert(clippie.binds, hl.bind(key, run, key_options))
  end
  local function on_release(key, run) on_key(key, run, { release = true }) end

  for _, key in ipairs({ "Left", "Right", "Up", "Down" }) do
    if not options.taken["plain " .. key] then
      local bind = hl.bind(key, function()
        -- After a crash while hovering, nobody else would give the keys back.
        if is_running(options.pid) then send("arrow " .. key) else clippie.stop() end
      end, { repeating = true, description = "Clippie: " .. key .. " in the bar" })
      bind:set_enabled(false)
      clippie.arrows[key] = bind
      table.insert(clippie.binds, bind)
    end
  end

  chord(options.history.name, options.history.key, "clipboard history", function() send("history") end)
  chord(options.bar.name, options.bar.key, "open the bar", function() send("bar") end)

  -- Digits go by key position: with Shift held, the "1" key no longer types a 1.
  for number = 1, 9 do
    chord(tostring(number), "code:" .. (number + 9), "paste copy " .. number, function()
      send("paste " .. number .. active_area())
      -- The pop-up closes itself for this, so it needs no release.
      if hold then hold.announced = false end
      end_hold()
    end)
  end
  if #options.share > 0 then
    for number = 1, 9 do
      with_held(options.share, "share " .. number, "code:" .. (number + 9), "share copy " .. number,
        function() send("share " .. number) end)
    end
  end
  for modifier, keys in pairs(key_names) do
    for _, key in ipairs(keys) do
      local place = place_of(modifier, key)
      on_key(key, function()
        pressed[place] = modifier
        modifiers_changed(options)
      end, {})
      -- Also on the lock screen and in a submap, or the key would seem to stay down.
      on_key(key, function()
        pressed[place] = nil
        modifiers_changed(options)
      end, { release = true, locked = true, submap_universal = true })
    end
  end

  local needed_distance = 0
  local function start_drag(distance)
    end_hold()
    drag_start = hl.get_cursor_pos()
    needed_distance = distance
    send("drag-start")
    if drag_start then watch_drag(drag_start, drag_checks) end
  end

  local in_apps = chord("mouse:272", "mouse:272", "copy by dragging", function() start_drag(0) end, { non_consuming = true })
  local in_terminals = chord("mouse:272", "mouse:272", "copy by dragging in a terminal", function()
    start_drag(0)
    drag_modifiers = modifiers_for(hl.get_active_window(), options.terminals)
    send_button("down")
  end)
  if in_apps and in_terminals then
    local function follow_window()
      local window = hl.get_active_window()
      local terminal = window ~= nil and is_terminal(window, options.terminals)
      in_apps:set_enabled(not terminal)
      in_terminals:set_enabled(terminal)
    end
    table.insert(clippie.subscriptions, hl.on("window.active", follow_window))
    follow_window()
  end

  if options.every_drag then
    -- Shift is how text is selected in a program that uses the mouse itself.
    for _, keys in ipairs({ "mouse:272", "SHIFT + mouse:272" }) do
      table.insert(clippie.binds, hl.bind(keys, function() start_drag(shortest_drag) end,
        { non_consuming = true, description = "Clippie: copy every drag" }))
    end
  end

  on_release("mouse:272", function()
    -- Hyprland keeps the release from the app too, after a press it never saw.
    if drag_modifiers then send_button("up") end
    drag_modifiers = nil
    local from, to = drag_start, hl.get_cursor_pos()
    drag_start = nil
    if not from then return end
    if to and has_moved(from, to, needed_distance) then
      send(string.format("drag-end %d %d %d %d", from.x // 1, from.y // 1, to.x // 1, to.y // 1))
    else
      send("drag-cancel")
    end
  end)
end
