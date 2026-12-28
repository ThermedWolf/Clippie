if clippie then clippie.stop() end

-- Runs inside Hyprland, added by hyprland_shortcuts.cpp and gone after a config
-- reload. It must not start with a comment: hyprctl reads "--" as a flag.
clippie = { binds = {} }

local key_names = {
  CTRL = { "Control_L", "Control_R" },
  -- Alt turns into Meta while Shift is down.
  ALT = { "Alt_L", "Alt_R", "Meta_L", "Meta_R" },
  SHIFT = { "Shift_L", "Shift_R" },
  SUPER = { "Super_L", "Super_R" },
}

local waiting = {}
local held = {}
local drag_start

local function send(message)
  hl.dispatch(hl.dsp.event("clippie:" .. message))
end

function clippie.stop()
  for _, bind in ipairs(clippie.binds) do bind:unbind() end
  clippie.binds = {}
end

-- options.modifiers: the keys held for every shortcut
-- options.history: the letter that opens the history
-- options.taken: which of the keys (letter, digits, "mouse:272") are in use elsewhere
function clippie.start(options)
  local chord_prefix = table.concat(options.modifiers, " + ") .. " + "

  local function chord(name, key, description, run, bind_options)
    if options.taken[name] then return end
    bind_options = bind_options or {}
    bind_options.description = "Clippie: " .. description
    table.insert(clippie.binds, hl.bind(chord_prefix .. key, run, bind_options))
  end

  -- Fires whatever else is held, and still lets apps see the key.
  local function on_release(key, run)
    local release_options = { release = true, transparent = true, ignore_mods = true, non_consuming = true }
    table.insert(clippie.binds, hl.bind(key, run, release_options))
  end

  chord(options.history, options.history, "clipboard history", function() send("history") end)

  -- Letters typed while the modifiers are down would act as shortcuts, so a
  -- paste is only announced once all of them are up. Digits go by key position:
  -- with Shift held, the "1" key no longer types a 1.
  for number = 1, 9 do
    chord(tostring(number), "code:" .. (number + 9), "paste copy " .. number, function()
      table.insert(waiting, number)
      for _, modifier in ipairs(options.modifiers) do held[modifier] = true end
    end)
  end
  for _, modifier in ipairs(options.modifiers) do
    for _, key in ipairs(key_names[modifier]) do
      on_release(key, function()
        held[modifier] = nil
        if next(held) then return end
        for _, number in ipairs(waiting) do send("paste " .. number) end
        waiting = {}
      end)
    end
  end

  chord("mouse:272", "mouse:272", "copy by dragging", function()
    drag_start = hl.get_cursor_pos()
    send("drag-start")
  end, { non_consuming = true })
  on_release("mouse:272", function()
    local from, to = drag_start, hl.get_cursor_pos()
    drag_start = nil
    if from and to then
      send(string.format("drag-end %d %d %d %d", from.x // 1, from.y // 1, to.x // 1, to.y // 1))
    end
  end)
end
