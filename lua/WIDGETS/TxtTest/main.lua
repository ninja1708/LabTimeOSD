-- TxtTest: EdgeTX widget. Shows the text typed on a web page (LabTimeOSD/flask
-- through the backpack's Wi-Fi, or the esp32/gate-wifi board), which
-- arrives through the radio's ELRS backpack as a head-tracking packet and
-- reaches EdgeTX as trainer inputs trn5..trn15.
-- SD card: /WIDGETS/TxtTest/main.lua
--
-- Radio set-up:
--   ELRS Lua -> Backpack: HT Enable = On, HT Start Channel = EdgeTX
--   Model -> Trainer: Master/CRSF
-- Option SendOSD = 1: the text (first 16 characters) also goes to the
-- Betaflight OSD Craft Name (MSP_SET_NAME over ELRS).
--
-- Frame (one byte per channel, r = 8 b + 4):
--   ch5 0x5A | ch6 message id | ch7 part<<4 | count | ch8-14 text | ch15 XOR ch5-14

local name = "TxtTest"
local options = {
  { "SendOSD", BOOL, 0 },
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

local function queueSetName(w, text)
  local data = { #text, 11 }
  for i = 1, #text do data[#data + 1] = string.byte(text, i) end
  local crc = 0
  for i = 1, #data do crc = bit32.bxor(crc, data[i]) end
  data[#data + 1] = crc
  w.chunks = {}
  local i = 1
  while i <= #data do
    local status = 0x20 + w.mspSeq
    if i == 1 then status = status + 0x10 end
    w.mspSeq = bit32.band(w.mspSeq + 1, 0x0F)
    local c = { 0xC8, 0xEA, status }
    for _ = 1, 7 do
      c[#c + 1] = data[i] or 0
      i = i + 1
    end
    w.chunks[#w.chunks + 1] = c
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
      if w.options.SendOSD == 1 then queueSetName(w, string.sub(t, 1, 16)) end
    end
  elseif b[1] ~= 124 then   -- 124: all zero (nothing received yet)
    w.bad = w.bad + 1
  end
  if #w.chunks > 0 and crossfireTelemetryPush() then
    crossfireTelemetryPush(0x7C, table.remove(w.chunks, 1))
  end
end

local function create(zone, opts)
  return { zone = zone, options = opts, chunks = {}, mspSeq = 0, parts = {}, count = 0,
           frames = 0, bad = 0, received = 0, text = nil, raw = {}, list = {} }
end

local function update(w, opts) w.options = opts end
local function background(w) work(w) end

local function refresh(w, event, touchState)
  work(w)
  -- Long ENTER or a tap clears the list.
  if event ~= nil and (event == EVT_VIRTUAL_ENTER_LONG or (EVT_TOUCH_TAP ~= nil and event == EVT_TOUCH_TAP)) then
    w.list = {}
  end
  local z = w.zone
  local barH = z.h >= 70 and 18 or 0           -- diagnostics bar at the bottom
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
    lcd.drawText(z.x + 6, z.y + z.h - barH, s, SMLSIZE + (w.frames > 0 and GREY or RED))
  end
end

return { name = name, options = options, create = create, update = update, refresh = refresh,
         background = background }
