-- PIR logic scope: scrolling level chart on screen (replaces daemon display temporarily)
local gpio = require("gpio")
local delay = require("delay")
local display = require("display")

local PIR_PIN = 8
local SAMPLE_MS = 200
local N = 320                      -- one column per sample -> ~64s window
local history = {}

local gpio_ok = pcall(gpio.set_direction, PIR_PIN, "input")
if not gpio_ok then
    print("[pir_scope] GPIO claim failed, exiting")
    return
end

local ok, screen = pcall(display.open)
if not ok then
    print("[pir_scope] display busy: " .. tostring(screen))
    return
end

local info = screen:info()
local W, H = info.width, info.height
local top_y = 28                    -- chart area top
local bot_y = H - 24                -- chart area bottom
local hi_y = top_y + 8              -- level-1 line
local lo_y = bot_y - 8              -- level-0 line

print("[pir_scope] running, GPIO" .. PIR_PIN .. " sample=" .. SAMPLE_MS .. "ms")

local function draw(last_lvl)
    screen:begin({ clear = { r = 6, g = 8, b = 14 } })
    -- title
    screen:text(8, 4, "PIR GPIO8  logic scope", { color = { r = 200, g = 206, b = 214 }, font_size = 16 })
    -- rails
    for x = 0, W - 1, 4 do
        screen:fill_rect(x, hi_y, 1, 1, { r = 60, g = 70, b = 80 })
        screen:fill_rect(x, lo_y, 1, 1, { r = 60, g = 70, b = 80 })
    end
    screen:text(8, hi_y - 18, "1", { color = { r = 0, g = 214, b = 255 }, font_size = 16 })
    screen:text(8, lo_y + 4, "0", { color = { r = 140, g = 150, b = 170 }, font_size = 16 })
    -- trace
    local n = #history
    local x0 = W - n
    local prev = nil
    for i, lvl in ipairs(history) do
        local x = x0 + i - 1
        local y = lvl == 1 and hi_y or lo_y
        if prev ~= nil and prev ~= lvl then
            -- vertical transition edge
            local a, b = math.min(y, prev_y), math.max(y, prev_y)
            for yy = a, b do
                screen:fill_rect(x, yy, 1, 1, { r = 255, g = 200, b = 0 })
            end
        end
        screen:fill_rect(x, y, 1, 3, lvl == 1 and { r = 57, g = 255, b = 20 } or { r = 0, g = 120, b = 255 })
        prev = lvl
        prev_y = y
    end
    -- bottom info
    local hi_count = 0
    for _, l in ipairs(history) do if l == 1 then hi_count = hi_count + 1 end end
    local info_s = string.format("%ds window  high=%.0f%%", (n * SAMPLE_MS) // 1000, 100 * hi_count / math.max(1, n))
    screen:text(8, H - 20, info_s, { color = { r = 170, g = 176, b = 186 }, font_size = 16 })
    screen:present()
end

local state = -1
while true do
    local lvl = gpio.get_level(PIR_PIN)
    if lvl ~= state then
        state = lvl
        print("[pir_scope] level -> " .. lvl)
    end
    history[#history + 1] = lvl
    if #history > N then table.remove(history, 1) end
    draw(lvl)
    delay.delay_ms(SAMPLE_MS)
end
