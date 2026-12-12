-- Khari (खरी): Mac side of the wireless touch pad.
-- Install: run mac/install.sh (copies this file and the macropad/ folder into
-- ~/.hammerspoon), and make sure ~/.hammerspoon/init.lua has:
--     macropad = require("macropad")
-- The board connects to ws://<this Mac>:8765/ws.
--
-- The buttons live in ~/.hammerspoon/macropad/config.json (see README for the format).
-- Edit it and choose "Send layout to board again" from the खरी menu bar item.

local M = {}
M.port = 8765
M.iconSize = 72                 -- app icon size in pixels on the board
M.logoMaxW, M.logoMaxH = 160, 56 -- logo box at the top left of the board's header
M.dir = os.getenv("HOME") .. "/.hammerspoon/macropad"
M.configPath = M.dir .. "/config.json"
M.defaultConfigPath = M.dir .. "/config.default.json"

---------------------------------------------------------------------------
-- Actions
---------------------------------------------------------------------------
local function runShell(cmd)
  -- Login shell, so your PATH is available
  hs.task.new("/bin/zsh", nil, { "-lc", cmd }):start()
end

local function mediaKey(key)
  hs.eventtap.event.newSystemKeyEvent(key, true):post()
  hs.eventtap.event.newSystemKeyEvent(key, false):post()
end

local savedMicVolume = 75

local function micMuted()
  local dev = hs.audiodevice.defaultInputDevice()
  if not dev then return false end
  local muted = dev:inputMuted()
  if muted == nil then return (dev:inputVolume() or 0) == 0 end
  return muted
end

local function toggleMic()
  local dev = hs.audiodevice.defaultInputDevice()
  if not dev then return end
  local want = not micMuted()
  -- Not every mic supports hardware mute; fall back to input volume 0.
  if not dev:setInputMuted(want) then
    if want then
      savedMicVolume = dev:inputVolume() or savedMicVolume
      dev:setInputVolume(0)
    else
      dev:setInputVolume(savedMicVolume)
    end
  end
end

local function outputMuted()
  local dev = hs.audiodevice.defaultOutputDevice()
  return dev and dev:muted() or false
end

-- Built-in actions. Those with `state` are toggles: the board lights them up while on.
local encode, send, newWidget -- defined below

local BUILTINS = {
  mic = { action = toggleMic, state = micMuted },
  sound = { action = function() mediaKey("MUTE") end, state = outputMuted },
  lock = { action = function() hs.caffeinate.lockScreen() end },
  display_sleep = { action = function() runShell("pmset displaysleepnow") end },
  sleep = { action = function() hs.caffeinate.systemSleep() end },
  dark_mode = { action = function()
    runShell([[osascript -e 'tell app "System Events" to tell appearance preferences to set dark mode to not dark mode']])
  end },
  reload = { action = function() hs.timer.doAfter(0.3, function() M.reloadConfig() end) end },
  -- Opens the apps themselves, which works even where the keyboard shortcut doesn't.
  -- Turns Khari's own screen off; a tap on it wakes it.
  pad_sleep = { action = function() send({ type = "sleep" }) end },
  mission_control = { action = function() hs.execute("open -b com.apple.exposelauncher") end },
  app_grid = { action = function() hs.execute("open -b com.apple.apps.launcher") end },
}

---------------------------------------------------------------------------
-- Apps and images
---------------------------------------------------------------------------
local appSearchDirs = {
  "/Applications", "/System/Applications", "/System/Applications/Utilities",
  "/Applications/Utilities", os.getenv("HOME") .. "/Applications", "/System/Library/CoreServices",
}

local function appPath(name)
  for _, dir in ipairs(appSearchDirs) do
    local path = dir .. "/" .. name .. ".app"
    if hs.fs.attributes(path) then return path end
  end
  return nil
end

local function installedApps()
  local seen, names = {}, {}
  for _, dir in ipairs(appSearchDirs) do
    local ok, iter, data = pcall(hs.fs.dir, dir)
    if ok and iter then
      for f in iter, data do
        local n = f:match("^(.+)%.app$")
        if n and not seen[n] then seen[n] = true; names[#names + 1] = n end
      end
    end
  end
  table.sort(names, function(a, b) return a:lower() < b:lower() end)
  return names
end

local function appImage(name)
  -- By bundle ID: iconForFile on a symlinked app (e.g. Safari) adds an alias badge.
  local path = appPath(name)
  local info = path and hs.application.infoForBundlePath(path)
  local img = info and info.CFBundleIdentifier and hs.image.imageFromAppBundle(info.CFBundleIdentifier)
  if not img and path then img = hs.image.iconForFile(path) end
  return img
end

-- The board gets images as 32-bit BMP, base64. We read the pixels ourselves and write
-- the BMP by hand: macOS's own BMP export garbles app icons (noise, repeated rows),
-- and its PNGs are 16-bit, which the board's PNG decoder can't read.
-- `bg(y)`, if given, returns the r, g, b (0-255) to flatten row y onto (opaque result).
local function le32(v)
  return string.char(v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, (v >> 24) & 0xFF)
end

local function unit(f)
  f = math.floor((f or 0) * 255 + 0.5)
  return f < 0 and 0 or (f > 255 and 255 or f)
end

local function encodeForBoard(img, w, h, bg)
  local rep = img:bitmapRepresentation({ w = w, h = h })
  if not rep then return nil end
  local px = {}
  for y = 0, h - 1 do
    local br, bgc, bb
    if bg then br, bgc, bb = bg(y) end
    for x = 0, w - 1 do
      local c = rep:colorAt({ x = x, y = y }) or {}
      local r, g, b = c.red, c.green, c.blue
      if r == nil then r = c.white or 0; g = r; b = r end
      local a = unit(c.alpha or 1)
      r, g, b = unit(r), unit(g), unit(b)
      if bg then
        r = (r * a + br * (255 - a) + 127) // 255
        g = (g * a + bgc * (255 - a) + 127) // 255
        b = (b * a + bb * (255 - a) + 127) // 255
        a = 255
      end
      px[#px + 1] = string.char(b, g, r, a)
    end
  end
  local pixels = table.concat(px)
  -- BITMAPFILEHEADER + BITMAPINFOHEADER, 32 bpp, top-down (negative height), BI_RGB
  local header = "BM" .. le32(54 + #pixels) .. le32(0) .. le32(54)
    .. le32(40) .. le32(w) .. le32((-h) & 0xFFFFFFFF) .. string.char(1, 0, 32, 0)
    .. le32(0) .. le32(#pixels) .. le32(2835) .. le32(2835) .. le32(0) .. le32(0)
  return hs.base64.encode(header .. pixels)
end

-- The board's background behind the logo: one flat color, 0x101010.
local function headerBackground()
  return 0x10, 0x10, 0x10
end

local imageCache = {}
local artImages = {} -- "art:<n>" -> hs.image (album art for widgets)

-- Keys: "app:<name>", "file:<path>" (tile pictures), "logo:<path>".
local function imageFor(key)
  if imageCache[key] then return imageCache[key] end
  local kind, value = key:match("^(%a+):(.+)$")
  local b64
  if kind == "app" then
    local img = appImage(value)
    b64 = img and encodeForBoard(img, M.iconSize, M.iconSize)
  elseif kind == "file" then
    local img = hs.image.imageFromPath(value)
    b64 = img and encodeForBoard(img, M.iconSize, M.iconSize)
  elseif kind == "art" then
    -- Album art on a widget tile: flattened onto the tile's glass, which runs from
    -- 0x26272C to 0x18181B over 112 rows; the art starts at row 12.
    local img = artImages[key]
    b64 = img and encodeForBoard(img, 88, 88, function(y)
      local t = (12 + y) / 111
      local function mix(a, b) return math.floor(a + (b - a) * t + 0.5) end
      return mix(0x26, 0x18), mix(0x27, 0x18), mix(0x2C, 0x1B)
    end)
    if not b64 then return nil end
  elseif kind == "logo" then
    local img = hs.image.imageFromPath(value)
    if img then
      local s = img:size()
      local scale = math.min(M.logoMaxW / s.w, M.logoMaxH / s.h)
      local w = math.max(1, math.floor(s.w * scale + 0.5))
      local h = math.max(1, math.floor(s.h * scale + 0.5))
      b64 = encodeForBoard(img, w, h, headerBackground)
    end
  end
  imageCache[key] = b64
  return b64
end
M.imageFor = imageFor

-- A small PNG data URL for the configurator's preview.
local function previewURL(img, size)
  if not img then return nil end
  local rep = img:bitmapRepresentation({ w = size, h = size }) or img
  return rep:encodeAsURLString(false, "PNG")
end

---------------------------------------------------------------------------
-- Config
---------------------------------------------------------------------------
local function readFile(path)
  local f = io.open(path, "r")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end

local function writeFile(path, s)
  local tmp = path .. ".tmp"
  local f = assert(io.open(tmp, "w"))
  f:write(s)
  f:close()
  assert(os.rename(tmp, path))
end

local function loadConfig()
  local raw = readFile(M.configPath)
  if not raw then
    raw = readFile(M.defaultConfigPath)
    if raw then writeFile(M.configPath, raw) end
  end
  local ok, cfg = pcall(hs.json.decode, raw or "")
  if not ok or type(cfg) ~= "table" or type(cfg.pages) ~= "table" then
    hs.alert.show("Khari: couldn't read config.json, using an empty layout")
    cfg = { version = 1, pages = {} }
  end
  return cfg, raw
end

local function actionFor(spec)
  spec = spec or {}
  local t = spec.type
  if t == "app" then
    return function() local p = appPath(spec.app or ""); if p then hs.application.launchOrFocus(p) end end
  elseif t == "keys" then
    -- A real keyboard marks arrow keys with the fn flag, and macOS ignores system
    -- shortcuts like ⌃↑ (Mission Control) or ⌃← (previous desktop) without it.
    local mods = spec.mods or {}
    local key = spec.key or ""
    if key == "up" or key == "down" or key == "left" or key == "right" then
      mods = { table.unpack(mods) }
      mods[#mods + 1] = "fn"
    end
    return function() hs.eventtap.keyStroke(mods, key, 0) end
  elseif t == "media" then
    return function() mediaKey(spec.key or "PLAY") end
  elseif t == "text" then
    return function() hs.eventtap.keyStrokes(spec.text or "") end
  elseif t == "url" then
    return function() hs.urlevent.openURL(spec.url or "") end
  elseif t == "shell" then
    return function() runShell(spec.command or "") end
  elseif t == "shortcut" then
    return function() runShell("shortcuts run " .. string.format("%q", spec.name or "")) end
  elseif t == "builtin" then
    local b = BUILTINS[spec.name or ""]
    return b and b.action or function() end, b and b.state
  end
  return function() end
end


---------------------------------------------------------------------------
-- Widgets: live tiles. A button whose action is { type = "widget", kind = ... }
-- shows data the Mac keeps sending: { title, icon, value, detail, progress (0-100,
-- -1 for no bar), image (picture key, "" for none) }. Kinds: now_playing, meeting,
-- stats, timer, custom.
---------------------------------------------------------------------------
local widgets = {}   -- id -> widget (see newWidget)
local artCount = 0
local function sendWidget(t) send(t) end

M.h24 = false
local function clockText(t)
  if M.h24 then return os.date("%H:%M", t) end
  return (os.date("%I:%M %p", t):gsub("^0", ""))
end

local function osa(script)
  local ok, result = hs.osascript.applescript(script)
  return ok and result or nil
end

-- Now playing (Music or Spotify) ------------------------------------------
local PLAYERS = {
  { app = "Music", bundle = "com.apple.Music", msDuration = false },
  { app = "Spotify", bundle = "com.spotify.client", msDuration = true },
}

local function playerInfo(p)
  if not hs.application.get(p.bundle) then return nil end
  local r = osa(string.format([[
    tell application "%s"
      if player state is stopped then return ""
      set t to current track
      return (player state as text) & linefeed & (name of t) & linefeed & (artist of t) & linefeed & (player position as text) & linefeed & ((duration of t) as text)
    end tell]], p.app))
  if not r or r == "" then return nil end
  local state, name, artist, pos, dur = r:match("^(.-)\n(.-)\n(.-)\n(.-)\n(.*)$")
  if not state then return nil end
  pos = tonumber((pos:gsub(",", "."))) or 0
  dur = tonumber((dur:gsub(",", "."))) or 0
  if p.msDuration then dur = dur / 1000 end
  return { player = p, playing = state == "playing", name = name, artist = artist, pos = pos, dur = dur }
end

local function currentPlayer()
  local paused
  for _, p in ipairs(PLAYERS) do
    local info = playerInfo(p)
    if info and info.playing then return info end
    paused = paused or info
  end
  return paused
end

-- Album art, fetched once per track; the board keeps only the latest few.
local function fetchArt(w, info)
  local track = info.player.app .. "\0" .. info.name .. "\0" .. info.artist
  if w.artTrack == track then return end
  w.artTrack, w.art = track, ""
  local function got(img)
    if not img or w.artTrack ~= track then return end
    artCount = artCount + 1
    local key = "art:" .. artCount
    artImages[key] = img
    artImages["art:" .. (artCount - 4)] = nil
    w.art = key
    w.next = 0 -- show it now
  end
  if info.player.app == "Spotify" then
    local url = osa('tell application "Spotify" to return artwork url of current track')
    if url and url:match("^https://") then hs.image.imageFromURL(url, got) end
  else
    local path = os.tmpname()
    local ok = osa(string.format([[
      tell application "Music" to set d to raw data of artwork 1 of current track
      set f to open for access (POSIX file "%s") with write permission
      set eof f to 0
      write d to f
      close access f
      return "ok"]], path))
    if ok then got(hs.image.imageFromPath(path)) end
    os.remove(path)
  end
end

local function nowPlaying(w)
  local info = currentPlayer()
  if not info then
    w.artTrack = nil
    return { title = w.label, value = "Nothing playing", detail = "Music or Spotify", progress = -1, image = "",
             icon = w.icon }
  end
  if w.span == 2 then fetchArt(w, info) end
  local pct = info.dur > 0 and math.floor(info.pos * 100 / info.dur) or -1
  return {
    title = info.player.app .. (info.playing and "" or " · Paused"),
    value = info.name, detail = info.artist, progress = pct, image = w.span == 2 and (w.art or "") or "",
    icon = info.playing and w.icon or "pause",
  }
end

local function nowPlayingTap()
  local info = currentPlayer()
  if info then osa(string.format('tell application "%s" to playpause', info.player.app))
  else mediaKey("PLAY") end
end

-- Meetings ------------------------------------------------------------------
-- From "Khari Calendar.app" (built by install.sh from macropad/calendar.swift): a
-- tiny background app, because macOS won't give Hammerspoon itself calendar access.
-- It lists today's and tomorrow's events from every account in the Calendar app.
local CAL_APP = M.dir .. "/Khari Calendar.app"
local calendar = { at = 0 } -- events, error, at (when read)

local function refreshCalendar()
  if calendar.task or not hs.fs.attributes(CAL_APP) then return end
  local out = os.tmpname()
  calendar.task = hs.task.new("/usr/bin/open", function()
    calendar.task = nil
    local raw = readFile(out) or ""
    os.remove(out)
    if raw:match("^%s*{") then
      local ok, data = pcall(hs.json.decode, raw)
      if ok and type(data) == "table" then
        calendar.events, calendar.error, calendar.at = data.events or {}, data.error, os.time()
      end
    end
    for _, w in pairs(widgets) do if w.kind == "meeting" or w.kind == "agenda" then w.next = 0 end end
  end, { "-g", "-j", "-W", "--stdout", out, CAL_APP })
  calendar.task:start()
end

-- Re-reads the calendar every 5 minutes; returns the events, or nil and a reason.
local function calendarEvents()
  if os.time() - calendar.at > 300 then refreshCalendar() end
  if not hs.fs.attributes(CAL_APP) then return nil, "Not set up", "Run install.sh again" end
  if calendar.error then return nil, "No access", "Allow Khari Calendar in Privacy" end
  if not calendar.events then return nil, "Checking…", "" end
  return calendar.events
end

local function sameDay(a, b) return os.date("%Y%m%d", a) == os.date("%Y%m%d", b) end

-- The meeting going on now, or the next one.
local function nextEvent(events)
  local now = os.time()
  for _, e in ipairs(events) do
    if e["end"] > now then return e end
  end
end

local function meeting(w)
  local base = { title = w.label, icon = w.icon, image = "" }
  local events, why, hint = calendarEvents()
  if not events then
    base.value, base.detail, base.progress = why, hint, -1
    return base
  end
  local e = nextEvent(events)
  local now = os.time()
  if not e then
    base.value, base.detail, base.progress = "No meetings", "Nothing else today or tomorrow", -1
    return base
  end
  base.value = e.title
  if now >= e.start then
    base.detail = "Now · until " .. clockText(e["end"])
    base.progress = math.floor((now - e.start) * 100 / math.max(1, e["end"] - e.start))
  else
    local mins = math.ceil((e.start - now) / 60)
    if not sameDay(e.start, now) then base.detail = "Tomorrow " .. clockText(e.start)
    elseif mins < 60 then base.detail = "in " .. mins .. " min · " .. clockText(e.start)
    else base.detail = clockText(e.start) end
    base.progress = -1
  end
  if (e.location or "") ~= "" then base.detail = base.detail .. " · " .. e.location end
  if (e.url or "") ~= "" and w.span >= 2 then base.detail = base.detail .. " · Tap to join" end
  return base
end

-- Today's meetings: the rest of today, one per line ("Now" for the current one).
local function agenda(w)
  local base = { title = w.label, icon = w.icon, image = "", list = "" }
  local events, why, hint = calendarEvents()
  if not events then
    base.value, base.detail, base.progress = why, hint, -1
    return base
  end
  local now = os.time()
  local left, total = {}, 0
  for _, e in ipairs(events) do
    if sameDay(e.start, now) then
      total = total + 1
      if e["end"] > now then left[#left + 1] = e end
    end
  end
  if #left == 0 then
    base.value = total > 0 and "All done today" or "No meetings today"
    local first = nil
    for _, e in ipairs(events) do if not sameDay(e.start, now) then first = e; break end end
    base.detail = first and ("Tomorrow from " .. clockText(first.start)) or "Nothing tomorrow either"
    base.progress = -1
    return base
  end
  base.title = string.format("%s · %d left", w.label, #left)
  local lines = {}
  for i = 1, math.min(3, #left) do
    local e = left[i]
    local when = now >= e.start and "Now" or clockText(e.start)
    local line = when .. "   " .. e.title
    if w.span >= 3 and (e.location or "") ~= "" then line = line .. " · " .. e.location end
    lines[#lines + 1] = line
  end
  if #left > 3 then lines[3] = lines[3] .. string.format("  (+%d)", #left - 3) end
  base.list = table.concat(lines, "\n")
  return base
end

-- Tap: join the current or next meeting's video call, or open Calendar.
local function meetingTap()
  local e = calendar.events and nextEvent(calendar.events)
  if e and (e.url or "") ~= "" then hs.urlevent.openURL(e.url)
  else hs.application.launchOrFocus("Calendar") end
  calendar.at = 0
end

-- Mac stats ----------------------------------------------------------------
local lastTicks
local function cpuPercent()
  local t = hs.host.cpuUsageTicks().overall
  local busy, total = t.user + t.system + t.nice, t.user + t.system + t.nice + t.idle
  local pct = 0
  if lastTicks and total > lastTicks.total then
    pct = math.floor((busy - lastTicks.busy) * 100 / (total - lastTicks.total) + 0.5)
  end
  lastTicks = { busy = busy, total = total }
  return pct
end

local function stats(w)
  local cpu = cpuPercent()
  local vm = hs.host.vmStat()
  local used = (vm.pagesActive + vm.pagesWiredDown + (vm.pagesUsedByVMCompressor or 0)) * vm.pageSize
  local mem = math.floor(used * 100 / vm.memSize + 0.5)
  local detail = "Memory " .. mem .. "%"
  local batt = hs.battery.percentage()
  if batt and batt ~= batt then batt = nil end -- no battery (a desktop Mac) reports NaN
  if batt then
    detail = detail .. " · Battery " .. math.floor(batt + 0.5) .. "%" .. (hs.battery.isCharging() and "+" or "")
  end
  if w.span == 1 then detail = "Mem " .. mem .. "%" .. (batt and (" · " .. math.floor(batt + 0.5) .. "%") or "") end
  return { title = w.label, icon = w.icon, value = "CPU " .. cpu .. "%", detail = detail, progress = cpu, image = "" }
end

-- Timer --------------------------------------------------------------------
local function timer(w)
  local total = (tonumber(w.spec.minutes) or 25) * 60
  local base = { title = w.label, icon = w.icon, image = "" }
  if not w.endsAt then
    base.value = string.format("%02d:00", total // 60)
    base.detail, base.progress = "Tap to start", -1
    return base
  end
  local left = w.endsAt - os.time()
  if left <= 0 then
    w.endsAt = nil
    hs.sound.getByName("Glass"):play()
    hs.notify.new({ title = "Khari", informativeText = (w.label or "Timer") .. " is done" }):send()
    sendWidget({ type = "toast", text = (w.label or "Timer") .. " is done" })
    return timer(w)
  end
  base.value = string.format("%02d:%02d", left // 60, left % 60)
  base.detail = "Ends " .. clockText(w.endsAt) .. " · tap to stop"
  base.progress = math.floor(left * 100 / total)
  return base
end

local function timerTap(w)
  if w.endsAt then w.endsAt = nil
  else w.endsAt = os.time() + (tonumber(w.spec.minutes) or 25) * 60 end
  w.next = 0
end

-- Custom: a shell command's output ----------------------------------------
local function runCustom(w)
  if w.task or (w.spec.command or "") == "" then return end
  w.task = hs.task.new(os.getenv("SHELL") or "/bin/zsh", function(code, out)
    w.task = nil
    out = out or ""
    local d
    local ok, j = pcall(hs.json.decode, out)
    if ok and type(j) == "table" then
      d = { value = tostring(j.value or ""), detail = tostring(j.detail or ""), progress = tonumber(j.progress) or -1 }
    else
      local lines = {}
      for line in (out .. "\n"):gmatch("(.-)\r?\n") do lines[#lines + 1] = line end
      d = { value = lines[1] or "", detail = lines[2] or "", progress = tonumber(lines[3] or "") or -1 }
      if code ~= 0 and d.value == "" then d.value, d.detail = "Error", "Exit code " .. tostring(code) end
    end
    d.progress = math.max(-1, math.min(100, math.floor(d.progress)))
    w.result = d
    w.next = 0
  end, { "-l", "-c", w.spec.command })
  w.task:start()
end

local function custom(w)
  local base = { title = w.label, icon = w.icon, image = "" }
  if (w.spec.command or "") == "" then
    base.value, base.detail, base.progress = "–", "Set a command", -1
    return base
  end
  local now = os.time()
  if not w.ranAt or now - w.ranAt >= math.max(2, tonumber(w.spec.interval) or 60) then
    w.ranAt = now
    runCustom(w)
  end
  local r = w.result or { value = "…", detail = "", progress = -1 }
  base.value, base.detail, base.progress = r.value, r.detail, r.progress
  return base
end

local function customTap(w)
  if (w.spec.tap or "") ~= "" then runShell(w.spec.tap) end
  w.ranAt = nil
  w.next = 0
end

local KINDS = {
  now_playing = { label = "Now playing", icon = "music_note", color = "#FF375F", span = 2, every = 2, data = nowPlaying, tap = nowPlayingTap },
  meeting = { label = "Next meeting", icon = "calendar_month", color = "#0A84FF", span = 2, every = 20, data = meeting, tap = meetingTap },
  agenda = { label = "Today", icon = "calendar_month", color = "#0A84FF", span = 2, every = 20, data = agenda, tap = meetingTap },
  stats = { label = "This Mac", icon = "bolt", color = "#30D158", span = 2, every = 3, data = stats, tap = function() hs.application.launchOrFocus("Activity Monitor") end },
  timer = { label = "Timer", icon = "timer", color = "#FF9F0A", span = 1, every = 1, data = timer, tap = timerTap },
  custom = { label = "Custom", icon = "star", color = "#BF5AF2", span = 1, every = 1, data = custom, tap = customTap },
}

-- A widget for button `b` (keeps a running timer across config reloads).
function newWidget(id, b, spec)
  local kind = KINDS[spec.kind] and spec.kind or "custom"
  local k = KINDS[kind]
  local old = widgets[id]
  local w = {
    id = id, kind = kind, spec = spec, label = (b.label and b.label ~= "") and b.label or k.label,
    icon = b.icon or k.icon, color = b.color or k.color,
    span = math.max(1, math.min(3, math.floor(tonumber(b.span) or k.span))),
    next = 0, endsAt = old and old.kind == kind and old.endsAt or nil,
  }
  w.tap = function() k.tap(w); M.updateWidgets() end
  widgets[id] = w
  return w
end

-- Sends each widget's data when it's due and has changed.
function M.updateWidgets(force)
  local now = hs.timer.secondsSinceEpoch()
  for id, w in pairs(widgets) do
    if force or now >= w.next then
      w.next = now + KINDS[w.kind].every
      local ok, d = pcall(KINDS[w.kind].data, w)
      if ok and d then
        d.type, d.id = "widget", id
        local enc = encode(d)
        if enc ~= w.lastSent then
          w.lastSent, w.data = enc, d
          sendWidget(d)
        end
      elseif not ok then
        print("khari widget " .. id .. ": " .. tostring(d))
      end
    end
  end
end

local byId, visiblePages, lastStates = {}, {}, {}

-- Turns the config into board buttons; app buttons for apps that aren't installed are left out.
local function buildPages()
  byId, visiblePages = {}, {}
  local previous = widgets
  widgets = {}
  for pi, p in ipairs(M.config.pages or {}) do
    local buttons = {}
    for bi, b in ipairs(p.buttons or {}) do
      local spec = b.action or {}
      local entry = nil
      local id = b.id or string.format("p%db%d", pi, bi)
      local image = (b.image and b.image ~= "") and ("file:" .. b.image) or nil
      if spec.type == "widget" then
        widgets = widgets or {}
        local saved = widgets
        widgets = previous                      -- so newWidget can keep a running timer
        local wd = newWidget(id, b, spec)
        widgets = saved
        widgets[id] = wd
        entry = { id = id, label = wd.label, icon = wd.icon, color = wd.color, widget = true, span = wd.span,
                  action = wd.tap }
      elseif spec.type == "app" then
        if appPath(spec.app or "") then
          entry = { id = id, label = (b.label and b.label ~= "") and b.label or spec.app, sub = b.sub,
                    icon = b.icon or "apps", image = image or ("app:" .. spec.app), color = b.color }
        end
      else
        entry = { id = id, label = b.label, sub = b.sub, sub_active = b.sub_active, icon = b.icon,
                  icon_active = b.icon_active, image = image, color = b.color }
      end
      if entry then
        if not entry.widget then entry.action, entry.state = actionFor(spec) end
        buttons[#buttons + 1] = entry
        byId[id] = entry
      end
    end
    if #buttons > 0 then visiblePages[#visiblePages + 1] = { name = p.name, buttons = buttons } end
  end
end

---------------------------------------------------------------------------
-- Messages to the board
---------------------------------------------------------------------------
function encode(t) return hs.json.encode(t) end

local function currentStates()
  local states = {}
  for id, b in pairs(byId) do
    if b.state then
      local ok, v = pcall(b.state)
      states[id] = (ok and v) and true or false
    end
  end
  return states
end

local function timeMessage()
  local now = os.time()
  local localT, utcT = os.date("*t", now), os.date("!*t", now)
  utcT.isdst = localT.isdst
  local out = hs.execute("defaults read -g AppleICUForce24HourTime 2>/dev/null")
  M.h24 = (out or ""):match("1") ~= nil
  return {
    type = "time", epoch = now, offset = math.floor(os.difftime(os.time(localT), os.time(utcT))),
    h24 = (out or ""):match("1") ~= nil,
  }
end
M.timeMessage = timeMessage

-- The layout, with the time, weather and button states bundled in ("also"), so a
-- freshly connected board gets everything in one message.
local function layoutMessage()
  local pages = {}
  for _, p in ipairs(visiblePages) do
    local buttons = {}
    for _, b in ipairs(p.buttons) do
      buttons[#buttons + 1] = {
        id = b.id, label = b.label, sub = b.sub, sub_active = b.sub_active, icon = b.icon,
        icon_active = b.icon_active, image = b.image, color = b.color, toggle = b.state ~= nil,
        widget = b.widget, span = b.widget and b.span or nil,
      }
    end
    pages[#pages + 1] = { name = p.name, buttons = buttons }
  end
  local logo = M.config.logo
  lastStates = currentStates()
  local also = { timeMessage(), { type = "state", states = lastStates } }
  if M.weather then also[#also + 1] = M.weather end
  for id, w in pairs(widgets) do
    if not w.data then
      local ok, d = pcall(KINDS[w.kind].data, w)
      if ok and d then d.type, d.id = "widget", id; w.data, w.lastSent = d, encode(d) end
    end
    if w.data then also[#also + 1] = w.data end
  end
  -- Minutes without a touch before Khari's screen sleeps (0 = never); the board wants seconds.
  local sleepAfter = tonumber(M.config.sleep_after) or 5
  return { type = "layout", pages = pages, logo = (logo and logo ~= "") and ("logo:" .. logo) or "",
           sleep_after = math.max(0, math.floor(sleepAfter * 60)), also = also }
end

function send(t)
  if M.server then pcall(function() M.server:send(encode(t)) end) end
end

-- Pushes only the states that changed (or all of them when `force`).
function M.pushStates(force)
  local now = currentStates()
  local changed, any = {}, false
  for id, v in pairs(now) do
    if force or lastStates[id] ~= v then changed[id] = v; any = true end
  end
  lastStates = now
  if any then send({ type = "state", states = changed }) end
end

-- Debug: ask the board to run a test action, e.g. macropad.debug("stats").
function M.debug(what) send({ type = "debug", ["do"] = what }) end

-- Re-reads config.json and sends the new layout to the board.
function M.reloadConfig()
  M.config = loadConfig()
  buildPages()
  send(layoutMessage())
end

-- Weather ------------------------------------------------------------------
-- From Open-Meteo (free, no API key) for this Mac's location. Hammerspoon asks once
-- for Location access; to skip that, set a fixed spot instead, e.g.
--   M.weatherLocation = { latitude = 38.90, longitude = -77.04 }
M.weatherLocation = nil
M.weatherEvery = 15 * 60 -- seconds between updates

-- WMO weather code -> { day icon, night icon, color, text }
local WX = {
  [0] = { "sunny", "clear_night", "#FFD60A", "Clear" },
  [1] = { "partly_cloudy_day", "partly_cloudy_night", "#FFD60A", "Mostly clear" },
  [2] = { "partly_cloudy_day", "partly_cloudy_night", "#FFD60A", "Partly cloudy" },
  [3] = { "cloud", "cloud", "#AEAEB2", "Cloudy" },
  [45] = { "foggy", "foggy", "#AEAEB2", "Fog" }, [48] = { "foggy", "foggy", "#AEAEB2", "Fog" },
  [51] = { "rainy_light", "rainy_light", "#64D2FF", "Drizzle" },
  [53] = { "rainy_light", "rainy_light", "#64D2FF", "Drizzle" },
  [55] = { "rainy_light", "rainy_light", "#64D2FF", "Drizzle" },
  [56] = { "rainy_light", "rainy_light", "#64D2FF", "Freezing drizzle" },
  [57] = { "rainy_light", "rainy_light", "#64D2FF", "Freezing drizzle" },
  [61] = { "rainy", "rainy", "#64D2FF", "Light rain" }, [63] = { "rainy", "rainy", "#64D2FF", "Rain" },
  [65] = { "rainy", "rainy", "#64D2FF", "Heavy rain" },
  [66] = { "rainy", "rainy", "#64D2FF", "Freezing rain" }, [67] = { "rainy", "rainy", "#64D2FF", "Freezing rain" },
  [71] = { "weather_snowy", "weather_snowy", "#FFFFFF", "Light snow" },
  [73] = { "weather_snowy", "weather_snowy", "#FFFFFF", "Snow" },
  [75] = { "weather_snowy", "weather_snowy", "#FFFFFF", "Heavy snow" },
  [77] = { "weather_snowy", "weather_snowy", "#FFFFFF", "Snow grains" },
  [80] = { "rainy", "rainy", "#64D2FF", "Showers" }, [81] = { "rainy", "rainy", "#64D2FF", "Showers" },
  [82] = { "rainy", "rainy", "#64D2FF", "Heavy showers" },
  [85] = { "weather_snowy", "weather_snowy", "#FFFFFF", "Snow showers" },
  [86] = { "weather_snowy", "weather_snowy", "#FFFFFF", "Snow showers" },
  [95] = { "thunderstorm", "thunderstorm", "#FFD60A", "Thunderstorm" },
  [96] = { "thunderstorm", "thunderstorm", "#FFD60A", "Thunderstorm" },
  [99] = { "thunderstorm", "thunderstorm", "#FFD60A", "Thunderstorm" },
}

local function useFahrenheit()
  local unit = hs.execute("defaults read -g AppleTemperatureUnit 2>/dev/null"):gsub("%s", "")
  if unit ~= "" then return unit == "Fahrenheit" end
  local region = (hs.host.locale.current() or ""):match("_(%u%u)")
  return region == "US" or region == "LR" or region == "MM" or region == "BS" or region == "KY" or region == "PW"
end

local function currentLocation()
  if M.weatherLocation then return M.weatherLocation end
  if not hs.location.servicesEnabled() then return nil end
  if not M.locationStarted then hs.location.start(); M.locationStarted = true end -- asks once
  local loc = hs.location.get()
  if loc and loc.latitude then return loc end
  return nil
end

M.weather = nil -- last weather message sent to the board

function M.updateWeather(send)
  local loc = currentLocation()
  if not loc then
    -- No fix yet (or Location access is still being asked for): try again soon.
    M.weatherRetry = hs.timer.doAfter(20, function() M.updateWeather(send) end) -- keep a reference
    return
  end
  local f = useFahrenheit()
  local url = string.format(
    "https://api.open-meteo.com/v1/forecast?latitude=%.2f&longitude=%.2f"
      .. "&current=temperature_2m,weather_code,is_day"
      .. "&daily=temperature_2m_max,temperature_2m_min&forecast_days=1&timezone=auto"
      .. "&temperature_unit=%s",
    loc.latitude, loc.longitude, f and "fahrenheit" or "celsius")
  hs.http.asyncGet(url, nil, function(code, body)
    if code ~= 200 then print("khari: weather HTTP " .. tostring(code)); return end
    local ok, d = pcall(hs.json.decode, body)
    if not ok or not d or not d.current then return end
    local c = d.current
    local w = WX[c.weather_code] or { "cloud", "cloud", "#AEAEB2", "—" }
    local day = c.is_day == 1
    local hi = d.daily and d.daily.temperature_2m_max and d.daily.temperature_2m_max[1]
    local lo = d.daily and d.daily.temperature_2m_min and d.daily.temperature_2m_min[1]
    local detail = w[4]
    if hi and lo then detail = string.format("%s · H %d° L %d°", w[4], math.floor(hi + 0.5), math.floor(lo + 0.5)) end
    M.weather = {
      type = "weather",
      icon = day and w[1] or w[2],
      color = (not day and c.weather_code <= 2) and "#BFC5FF" or w[3],
      temp = string.format("%d°", math.floor(c.temperature_2m + 0.5)),
      detail = detail,
    }
    send(M.weather)
  end)
end


---------------------------------------------------------------------------
-- Server
---------------------------------------------------------------------------
local function onMessage(raw)
  local ok, msg = pcall(hs.json.decode, raw)
  if not ok or type(msg) ~= "table" then return "" end

  if msg.type == "hello" then
    return encode(layoutMessage())
  elseif msg.type == "get_image" then
    -- Sent in parts: the board's WebSocket library drops messages over 15 KB.
    local key = tostring(msg.key)
    local b64 = imageFor(key)
    if not b64 then return "" end
    local chunk = 12000
    local parts = math.ceil(#b64 / chunk)
    for i = 1, parts do
      send({ type = "image", key = key, part = i, parts = parts,
             data = b64:sub((i - 1) * chunk + 1, i * chunk) })
    end
    return ""
  elseif msg.type == "log" then
    -- Debug replies from the board: kept in macropad/board.log.
    local f = io.open(M.dir .. "/board.log", "a")
    if f then f:write(os.date("%H:%M:%S "), tostring(msg.text), "\n"); f:close() end
    return ""
  elseif msg.type == "press" then
    local b = byId[msg.id]
    if not b then return encode({ type = "toast", text = "Unknown button" }) end
    local okAction, err = pcall(b.action)
    if not okAction then
      print("khari: " .. tostring(b.id) .. " failed: " .. tostring(err))
      return encode({ type = "toast", text = (b.label or b.id) .. " failed" })
    end
    M.stateTimer = hs.timer.doAfter(0.2, function() M.pushStates(false) end)
    return encode({ type = "ack", id = msg.id })
  end
  return ""
end

---------------------------------------------------------------------------
-- Configurator window (menu bar: खरी > Configure…)
---------------------------------------------------------------------------
local appIconCache = {}

local configurator = {}

-- Requests from the configurator page. Each returns a value sent back to the page.
function configurator.init()
  local _, raw = loadConfig()
  return { config = raw, apps = installedApps(), weather = M.weather }
end

function configurator.appIcon(args)
  local name = args.name or ""
  if appIconCache[name] == nil then
    appIconCache[name] = previewURL(appImage(name), 128) or false
  end
  return appIconCache[name] or nil
end

function configurator.fileImage(args)
  local img = args.path and hs.image.imageFromPath(args.path)
  if not img then return nil end
  if args.keepAspect then return img:encodeAsURLString(false, "PNG") end
  return previewURL(img, 128)
end

function configurator.chooseImage()
  local r = hs.dialog.chooseFileOrFolder("Choose an image", os.getenv("HOME"), true, false, false,
    { "png", "jpg", "jpeg", "gif", "tif", "tiff", "heic", "bmp", "icns", "pdf", "svg", "webp" })
  return r and r["1"] or nil
end

function configurator.save(args)
  local ok, cfg = pcall(hs.json.decode, args.json or "")
  if not ok or type(cfg) ~= "table" or type(cfg.pages) ~= "table" then
    return { ok = false, error = "The layout couldn't be read." }
  end
  writeFile(M.configPath, args.json)
  -- Pictures may have changed on disk under the same name.
  for k in pairs(imageCache) do
    if k:match("^file:") or k:match("^logo:") then imageCache[k] = nil end
  end
  M.config = cfg
  buildPages()
  local msg = encode(layoutMessage())
  send(hs.json.decode(msg))
  return { ok = true, bytes = #msg }
end

function configurator.test(args)
  local spec = args.action or {}
  local action = actionFor(spec)
  local ok, err = pcall(action)
  M.stateTimer = hs.timer.doAfter(0.2, function() M.pushStates(false) end)
  return { ok = ok, error = not ok and tostring(err) or nil }
end

function configurator.defaults()
  return readFile(M.defaultConfigPath)
end

function configurator.revealConfig()
  hs.execute(string.format("open -R %q", M.configPath))
end

local function reply(id, value)
  if not M.web then return end
  M.web:evaluateJavaScript(string.format("window.__mpReply(%d, %s)", id, encode({ v = value })))
end

function M.configure()
  if M.web then
    M.web:show():bringToFront()
    M.web:hswindow():focus()
    return
  end
  local uc = hs.webview.usercontent.new("mp")
  uc:setCallback(function(m)
    local ok, req = pcall(hs.json.decode, m.body or "")
    if not ok or type(req) ~= "table" then return end
    local handler = configurator[req.cmd or ""]
    local okCall, result = pcall(function() return handler and handler(req.args or {}) end)
    if not okCall then
      print("khari configurator: " .. tostring(req.cmd) .. " failed: " .. tostring(result))
      result = nil
    end
    reply(req.id or 0, result)
  end)

  local screen = hs.screen.mainScreen():frame()
  local w, h = math.min(1240, screen.w - 80), math.min(820, screen.h - 80)
  local rect = { x = screen.x + (screen.w - w) / 2, y = screen.y + (screen.h - h) / 2, w = w, h = h }
  M.web = hs.webview.new(rect, { developerExtrasEnabled = true }, uc)
    :windowTitle("Khari")
    -- fullSizeContentView keeps the title bar solid on recent macOS, where it is
    -- otherwise see-through glass with nothing behind it.
    :windowStyle({ "titled", "closable", "resizable", "miniaturizable", "fullSizeContentView" })
    :allowTextEntry(true)
    :allowNewWindows(false)
    :darkMode(true)
    :deleteOnClose(true)
    :windowCallback(function(action, wv)
      if action == "closing" and M.web == wv then M.web = nil end
    end)
    :url("file://" .. M.dir .. "/configurator.html")
    :level(hs.drawing.windowLevels.normal) -- an ordinary window, not always on top
    :show()
    :bringToFront()
  pcall(function() M.web:titleVisibility("hidden") end)
  hs.focus()
end

local function setupMenu()
  if M.menu then M.menu:delete() end
  M.menu = hs.menubar.new()
  M.menu:setTitle("खरी")
  M.menu:setTooltip("Khari")
  M.menu:setMenu(function()
    local items = {}
    -- The configurator (macropad/configurator.html) is optional.
    if hs.fs.attributes(M.dir .. "/configurator.html") then
      items[#items + 1] = { title = "Configure…", fn = M.configure }
    end
    items[#items + 1] = { title = "Edit config.json", fn = function() hs.execute(string.format("open -t %q", M.configPath)) end }
    items[#items + 1] = { title = "Send layout to board again", fn = M.reloadConfig }
    return items
  end)
end

function M.start()
  M.config = loadConfig()
  buildPages()

  if M.server then M.server:stop() end
  M.server = hs.httpserver.new(false, false)
  M.server:setPort(M.port)
  M.server:setCallback(function() return "Khari helper is running.", 200, {} end)
  M.server:websocket("/ws", onMessage)
  M.server:start()

  if M.timer then M.timer:stop() end
  M.timer = hs.timer.doEvery(1.5, function() M.pushStates(false) end)
  if M.clockTimer then M.clockTimer:stop() end
  M.clockTimer = hs.timer.doEvery(600, function() send(timeMessage()) end)
  if M.widgetTimer then M.widgetTimer:stop() end
  M.widgetTimer = hs.timer.doEvery(1, function() M.updateWidgets(false) end)
  if M.weatherTimer then M.weatherTimer:stop() end
  M.weatherTimer = hs.timer.doEvery(M.weatherEvery, function() M.updateWeather(send) end)
  M.updateWeather(send)

  setupMenu()
  hs.alert.show("Khari is listening on port " .. M.port)
end

M.start()
return M
