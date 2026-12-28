if clippie then clippie.stop() end

-- Runs inside Hyprland, added by hyprland_shortcuts.cpp and gone after a config
-- reload. It must not start with a comment: hyprctl reads "--" as a flag.
clippie = { binds = {} }

local waiting = {}
local held = { control = false, alt = false }
local drag_start

local function send(message)
  hl.dispatch(hl.dsp.event("clippie:" .. message))
end

function clippie.stop()
  for _, bind in ipairs(clippie.binds) do bind:unbind() end
  clippie.binds = {}
end

-- `taken` holds the shortcuts another program or the user already uses.
function clippie.start(taken)
  local function chord(keys, description, run, options)
    if taken[keys] then return end
    options = options or {}
    options.description = "Clippie: " .. description
    table.insert(clippie.binds, hl.bind(keys, run, options))
  end

  -- Fires whatever else is held, and still lets apps see the key.
  local function on_release(key, run)
    local options = { release = true, transparent = true, ignore_mods = true, non_consuming = true }
    table.insert(clippie.binds, hl.bind(key, run, options))
  end

  chord("CTRL + ALT + V", "clipboard history", function() send("history") end)

  -- Letters typed while Ctrl+Alt is down would act as shortcuts, so a paste is
  -- only announced once both keys are up.
  for number = 1, 9 do
    chord("CTRL + ALT + " .. number, "paste copy " .. number, function()
      table.insert(waiting, number)
      held.control, held.alt = true, true
    end)
  end
  local function released(modifier)
    return function()
      held[modifier] = false
      if held.control or held.alt then return end
      for _, number in ipairs(waiting) do send("paste " .. number) end
      waiting = {}
    end
  end
  on_release("Control_L", released("control"))
  on_release("Control_R", released("control"))
  on_release("Alt_L", released("alt"))
  on_release("Alt_R", released("alt"))

  chord("CTRL + ALT + mouse:272", "copy by dragging", function()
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
