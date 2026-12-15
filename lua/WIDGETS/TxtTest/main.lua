-- TxtTest: EdgeTX widget. Shows the lap results of the gate (esp32/gate-wifi).
-- They arrive through the radio's ELRS backpack as a head-tracking packet and
-- reach EdgeTX as trainer inputs trn5..trn15.
-- SD card: /WIDGETS/TxtTest/main.lua
--
-- Radio set-up:
--   ELRS Lua -> Backpack: HT Enable = On, HT Start Channel = EdgeTX
--   Model -> Trainer: Master/CRSF
--   ELRS Lua -> Telem Ratio: anything but Off (for the OSD)
--
-- Option OSD: the text also goes to the Betaflight OSD, as MSP2_SET_TEXT over
-- ELRS. It is never saved in the flight controller's EEPROM.
--   0  off
--   1  four lines in Custom Message 1-4 (Betaflight 2025.12 and later):
--      L3 12.48 | BEST 11.92 | AVG 12.30 | LAPS 3
--      An older Betaflight refuses them; then one line goes to Craft Name.
--   2  only the one line in Craft Name (Betaflight 4.4 and later)
-- ELRS carries these texts slowly: 5 bytes for each telemetry packet that
-- comes back. So only changed texts go out, in as few bytes as possible, and
-- a missing answer is given time. Telem Ratio 1:2 to 1:8 makes it quick.
-- The channel is picked on the gate's page: only that one's laps arrive here.
-- Do not run the Betaflight or ELRS Lua tool at the same time.
--
-- Frame (one byte per channel, r = 8 b + 4):
--   ch5 0x5A | ch6 message id | ch7 part<<4 | count | ch8-14 text | ch15 XOR ch5-14

local name = "TxtTest"
local VERSION = "v7"   -- shown on the OSD line: which script the radio runs
local options = {
  { "OSD", VALUE, 1, 0, 2 },
}

local WHITE = lcd.RGB(255, 255, 255)
local GREY = lcd.RGB(150, 150, 150)
local GREEN = lcd.RGB(40, 210, 90)
local RED = lcd.RGB(240, 70, 60)

local KEEP = 20   -- messages kept in the list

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
          w.osdState, w.osdBad = "tylko Craft Name (Betaflight bez Custom Message)", false
        else
          w.osdState, w.osdBad = "dron odrzucil tekst", true
        end
      else
        w.osdState, w.osdBad = "OK, dron przyjal " .. w.sending.text, false
      end
      w.sending, w.silent = nil, 0
    end
  end
end

local function workOsd(w)
  if w.options.OSD == 0 then
    w.osdState, w.osdBad = "wylaczone (opcja OSD = 1 lub 2)", true
    w.chunks, w.sending = {}, nil
    return
  end
  readAnswers(w)
  local up = (getRSSI() or 0) > 0
  if not up then
    w.osdState, w.osdBad = "brak polaczenia z dronem", true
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
      table.remove(w.chunks, 1)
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
      w.osdState, w.osdBad = "brak odpowiedzi x" .. w.silent .. ": ustaw Telem Ratio 1:4", true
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
      w.list[#w.list + 1] = t
      if #w.list > KEEP then table.remove(w.list, 1) end
      textToOsd(w, t)
    end
  elseif b[1] ~= 124 then   -- 124: all zero (nothing received yet)
    w.bad = w.bad + 1
  end
  workOsd(w)
end

local function create(zone, opts)
  return { zone = zone, options = opts, chunks = {}, mspSeq = 0, parts = {}, count = 0,
           frames = 0, bad = 0, received = 0, text = nil, raw = {}, list = {},
           osd = {}, stats = {}, silent = 0, sentAt = 0, up = false, osdState = "", osdBad = false }
end

local function update(w, opts)
  w.options = opts
  w.osd, w.chunks, w.sending, w.noCustom = {}, {}, nil, false
  if w.text then textToOsd(w, w.text) end
end
local function background(w) work(w) end

local function refresh(w, event, touchState)
  work(w)
  -- Long ENTER or a tap clears the list.
  if event ~= nil and (event == EVT_VIRTUAL_ENTER_LONG or (EVT_TOUCH_TAP ~= nil and event == EVT_TOUCH_TAP)) then
    w.list = {}
  end
  local z = w.zone
  local barH = z.h >= 70 and 34 or 0           -- two diagnostics lines at the bottom
  local listH = z.h - barH - 4
  -- Normal font if at least 10 lines fit, otherwise the small one.
  local font, lineH = 0, 21
  if listH / lineH < 10 then font, lineH = SMLSIZE, 16 end
  local rows = math.max(1, math.floor(listH / lineH))

  if #w.list == 0 then
    lcd.drawText(z.x + 6, z.y + 4, "Czekam na tekst", font + WHITE)
  else
    local first = math.max(1, #w.list - rows + 1)   -- newest at the bottom
    local y = z.y + 2
    for k = first, #w.list do
      local color = (k == #w.list) and GREEN or WHITE
      lcd.drawText(z.x + 6, y, w.list[k], font + color)
      y = y + lineH
    end
  end

  if barH > 0 then
    local ago = w.at and math.floor((getTime() - w.at) / 100) or -1
    local r = ""
    for k = 1, 11 do r = r .. (w.raw[k] or 0) .. " " end
    local s = "odebrano " .. w.received .. (ago >= 0 and (", " .. ago .. " s temu") or "") ..
              " | ramki " .. w.frames .. " bledne " .. w.bad .. " | trn " .. r
    lcd.drawText(z.x + 6, z.y + z.h - barH, "OSD " .. VERSION .. ": " .. w.osdState, SMLSIZE + (w.osdBad and RED or GREEN))
    lcd.drawText(z.x + 6, z.y + z.h - 17, s, SMLSIZE + (w.frames > 0 and GREY or RED))
  end
end

return { name = name, options = options, create = create, update = update, refresh = refresh,
         background = background }
