-- LapT: the lap results of the gate (esp32/gate-wifi) on radios with a black
-- and white screen: RadioMaster Pocket, Boxer, Zorro, TX12. Radios with a
-- colour screen use the widget /WIDGETS/TxtTest instead.
-- SD card: /SCRIPTS/TELEMETRY/LapT.lua
--
-- Radio set-up:
--   ELRS Lua -> Backpack: HT Enable = On, HT Start Channel = EdgeTX
--   ELRS Lua -> Telem Ratio: 1:4 (for the OSD)
--   Model -> Trainer: Master/CRSF
--   Model -> Display: Screen 1 = Script, LapT. Then hold TELE (or PAGE) on the
--   main screen to see it. It works in the background too.
--
-- The laps also go to the Betaflight OSD. OSD below:
--   0  off
--   1  four lines in Custom Message 1-4 (Betaflight 2025.12 and later); an
--      older one refuses them, then one line goes to Craft Name
--   2  only the one line in Craft Name (Betaflight 4.4 and later)
-- The receiving and OSD code is the widget's. These radios have no "table"
-- library in Lua.
local OSD = 1
local VERSION = "v2"

local function readByte(n)
  local x = getValue("trn" .. n) / 2
  local b = math.floor(((x * 8 / 5 + 992) - 4) / 8 + 0.5)
  if b < 0 then b = 0 elseif b > 255 then b = 255 end
  return b
end

-- ---- OSD: MSP2_SET_TEXT in CRSF frames ------------------------------------------
-- One text at a time: its frames go out, then the flight controller's answer
-- is awaited. No answer: the text is sent again. A text it refuses is dropped.
local MSP_WRITE, MSP_RESP = 0x7C, 0x7B
local RADIO, FC = 0xEA, 0xC8
local CRAFT_NAME, CUSTOM_MSG = 2, 7     -- MSP2_SET_TEXT types (7..10 = message 1..4)

local function setOsd(w, kind, text)
  -- The OSD font has symbols in place of the lower-case letters.
  text = string.upper(string.sub(text, 1, 16))
  if w.osd[kind] and w.osd[kind].text == text then return end
  w.osd[kind] = { text = text, dirty = true }
end

local function startText(w, kind, text)
  local n = #text
  local data = { 0, 0x07, 0x30, n + 2, 0, kind, n }
  for i = 1, n do data[#data + 1] = string.byte(text, i) end
  w.chunks = {}
  -- Betaflight with Custom Messages takes a text in one frame; an older one
  -- may need the fixed size of 7 data bytes.
  local size = kind >= CUSTOM_MSG and #data or 7
  local i = 1
  while i <= #data do
    local status = 0x40 + w.mspSeq
    if i == 1 then status = status + 0x10 end
    w.mspSeq = bit32.band(w.mspSeq + 1, 0x0F)
    local c = { FC, RADIO, status }
    for _ = 1, size do
      c[#c + 1] = data[i] or 0
      i = i + 1
    end
    w.chunks[#w.chunks + 1] = c
  end
  w.sending = { kind = kind, text = text }
end

local function readAnswers(w)
  for _ = 1, 10 do
    local command, d = crossfireTelemetryPop()
    if command == nil then return end
    if command == MSP_RESP and w.sending and #w.chunks == 0 and d[1] == RADIO and d[2] == FC
       and d[3] and d[5] == 0x07 and d[6] == 0x30 then
      local slot = w.osd[w.sending.kind]
      if slot and slot.text == w.sending.text then slot.dirty = false end
      if d[3] >= 0x80 then
        if w.sending.kind >= CUSTOM_MSG then w.noCustom = true end
        if w.noCustom then
          w.osdState, w.osdBad = "OK, tylko Craft Name", false
        else
          w.osdState, w.osdBad = "dron odrzucil tekst", true
        end
      else
        w.osdState, w.osdBad = "OK", false
      end
      w.sending, w.silent = nil, 0
    end
  end
end

local function workOsd(w)
  if w.options.OSD == 0 then
    w.osdState, w.osdBad = "wylaczone", true
    w.chunks, w.sending = {}, nil
    return
  end
  readAnswers(w)
  local up = (getRSSI() or 0) > 0
  if not up then
    w.osdState, w.osdBad = "brak drona", true
    w.chunks, w.sending, w.up = {}, nil, false
    return
  end
  if not w.up then          -- connected (again): the quad may have restarted
    w.up, w.silent, w.noCustom = true, 0, false
    w.osdState, w.osdBad = "polaczono", false
    for _, slot in pairs(w.osd) do slot.dirty = true end
  end
  if #w.chunks > 0 then
    if crossfireTelemetryPush(MSP_WRITE, w.chunks[1]) then
      for i = 1, #w.chunks do w.chunks[i] = w.chunks[i + 1] end
      w.sentAt = getTime()
    end
    return
  end
  local craftOnly = w.options.OSD == 2 or w.noCustom == true
  if w.sending then
    -- 4 s, then longer and longer: a repeat too early only fills the link.
    if getTime() - w.sentAt < math.min(400 + 300 * w.silent, 1500) then return end
    w.sending, w.silent = nil, w.silent + 1
    if w.silent >= 2 then
      w.osdState, w.osdBad = "cisza, Telem Ratio?", true
    end
  end
  for _, kind in ipairs({ CUSTOM_MSG, CUSTOM_MSG + 1, CUSTOM_MSG + 2, CUSTOM_MSG + 3, CRAFT_NAME }) do
    local slot = w.osd[kind]
    if slot and slot.dirty and (kind == CRAFT_NAME) == craftOnly then
      startText(w, kind, slot.text)
      return
    end
  end
end

-- "23.41" or "1:42.3" in seconds, nil if it is neither.
local function seconds(t)
  local m, s = string.match(t, "^(%d+):(%d+%.?%d*)$")
  if m then return tonumber(m) * 60 + tonumber(s) end
  return tonumber(t)
end

-- A new text from the backpack: what the OSD shows.
local function textToOsd(w, t)
  local ch, lap, rest = string.match(t, "^(R%d) L(%d+) (.+)$")
  local line = t
  local l1, l2, l3, l4 = t, " ", " ", " "
  w.last = nil
  if ch then
    local st = w.stats[ch]
    local last, best = string.match(rest, "^(%S+) B(%S+)$")
    local avg          -- sent after a lap was deleted on the gate's page
    if not last then last, best, avg = string.match(rest, "^(%S+) B(%S+) A(%S+)$") end
    if rest == "GO" or not st or (lap == "1" and st.lap ~= "1") then   -- a new battery
      st = { n = 0, sum = 0, lap = 0 }
      w.stats[ch] = st
    end
    if last and seconds(last) and st.lap ~= lap then   -- the same lap twice counts once
      st.n, st.sum, st.lap = st.n + 1, st.sum + seconds(last), lap
    end
    w.channel, w.lap, w.last, w.best = ch, lap, last, best
    w.avg = avg or last and string.format("%.2f", st.sum / math.max(st.n, 1)) or nil
    if last then
      line = "L" .. lap .. " " .. last .. " B" .. best
      if #line > 16 then line = "L" .. lap .. " " .. last end
      l1, l2 = "L" .. lap .. " " .. last, "BEST " .. best
      l3 = avg and "AVG " .. avg or st.n > 0 and string.format("AVG %.2f", st.sum / st.n) or " "
      l4 = "LAPS " .. lap
    else
      line = ch .. " " .. rest
      l1 = line
    end
  end
  setOsd(w, CRAFT_NAME, line)
  if w.options.OSD ~= 2 then
    setOsd(w, CUSTOM_MSG, l1)
    setOsd(w, CUSTOM_MSG + 1, l2)
    setOsd(w, CUSTOM_MSG + 2, l3)
    setOsd(w, CUSTOM_MSG + 3, l4)
  end
end

local function work(w)
  local b, x = {}, 0
  for k = 1, 11 do
    b[k] = readByte(4 + k)
    if k <= 10 then x = bit32.bxor(x, b[k]) end
  end
  w.raw = b
  if b[1] == 0x5A and b[11] == x then
    w.frames = w.frames + 1
    local id, part, count = b[2], bit32.rshift(b[3], 4), bit32.band(b[3], 0x0F)
    if id ~= w.id then
      w.id, w.parts, w.count = id, {}, count
    end
    local s = ""
    for k = 4, 10 do
      if b[k] >= 32 and b[k] <= 126 then s = s .. string.char(b[k]) end
    end
    w.parts[part] = s
    local done = true
    for p = 0, w.count - 1 do
      if not w.parts[p] then done = false end
    end
    if done and w.doneId ~= id then
      w.doneId = id
      local t = ""
      for p = 0, w.count - 1 do t = t .. w.parts[p] end
      w.text = t
      w.received = w.received + 1
      w.at = getTime()
      textToOsd(w, t)
    end
  elseif b[1] ~= 124 then   -- 124: all zero (nothing received yet)
    w.bad = w.bad + 1
  end
  workOsd(w)
end

local w = { options = { OSD = OSD }, chunks = {}, mspSeq = 0, parts = {}, count = 0, frames = 0, bad = 0,
            received = 0, raw = {}, osd = {}, stats = {}, silent = 0, sentAt = 0, up = false,
            osdState = "", osdBad = false }

local function background() work(w) end

local function run(event)
  work(w)
  lcd.clear()
  local title = " LapT " .. VERSION
  if w.last then title = " " .. w.channel .. "  okrazenie " .. w.lap end
  lcd.drawFilledRectangle(0, 0, 128, 9)
  lcd.drawText(0, 1, title, SMLSIZE + INVERS)
  if w.last then
    lcd.drawText(2, 12, w.last, DBLSIZE)
    lcd.drawText(2, 32, "Naj " .. w.best, 0)
    lcd.drawText(2, 43, "Sr " .. w.avg, 0)
  elseif w.text then
    lcd.drawText(2, 20, w.text, #w.text > 20 and SMLSIZE or 0)   -- READY, GO or a test text
  else
    lcd.drawText(2, 16, "Czekam na bramke", 0)
    lcd.drawText(2, 30, "ramki " .. w.frames .. "  bledne " .. w.bad, SMLSIZE)
  end
  lcd.drawText(2, 56, "OSD " .. w.osdState, SMLSIZE)
  return 0
end

return { run = run, background = background }
