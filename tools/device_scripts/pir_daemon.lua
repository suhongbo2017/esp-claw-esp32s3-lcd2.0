-- Persistent PIR presence daemon (auto-started at boot via router rule)
-- GPIO8 = HC-SR501 OUT. Debounced; shows status page while someone is present,
-- then releases the display back to System UI after a quiet period.
local gpio = require("gpio")
local led_strip = require("led_strip")
local delay = require("delay")
local display = require("display")

local PIR_PIN = 8
local POLL_MS = 250
local CONFIRM_SAMPLES = 6   -- 1.5s of sustained level before state switch (filters 1s ripple pulses)
local QUIET_MS = 12000      -- no motion for this long -> release display
local CLEAR_HOLD_MS = 4000  -- show CLEAR page briefly before release

gpio.set_direction(PIR_PIN, "input")
print("[pir_daemon] started, polling GPIO" .. PIR_PIN)

-- onboard RGB LED (DevKitC-1: GPIO48 or GPIO38)
local onboard = nil
for _, p in ipairs({ 48, 38 }) do
    local ok, s = pcall(led_strip.new, p, 1)
    if ok then
        onboard = s
        print("[pir_daemon] onboard LED on GPIO" .. p)
        break
    end
end
local function write_state_file(lvl)
    local f = io.open("/fatfs/static/pir_state.txt", "w")
    if f then
        f:write(lvl == 1 and "1" or "0")
        f:close()
    end
end

write_state_file(0)

local function onboard_set(r, g, b)
    if onboard then
        onboard:set_pixel(0, r, g, b)
        onboard:refresh()
    end
end

local screen = nil
local state = 0
local pending = 0
local pending_lvl = nil
local last_motion_tick = 0
local tick = 0

local function open_screen()
    if screen then return true end
    local ok, s = pcall(display.open)
    if ok then screen = s return true end
    return false
end

local function draw(state_, quiet_secs)
    if not open_screen() then return end
    local info = screen:info()
    local W, H = info.width, info.height
    local bg, fg, label
    if state_ == 1 then
        bg = { r = 6, g = 40, b = 12 }
        fg = { r = 57, g = 255, b = 20 }    -- neon green
        label = "MOTION"
    else
        bg = { r = 6, g = 8, b = 16 }
        fg = { r = 0, g = 214, b = 255 }    -- neon cyan
        label = "CLEAR"
    end
    screen:begin({ clear = bg })
    screen:stroke_rect(4, 4, W - 8, H - 8, fg)
    local tw, th = screen:measure_text(label, { font_size = 56 })
    screen:text((W - tw) // 2, (H - th) // 2 - 20, label, { color = fg, font_size = 56 })
    local sub = string.format("PIR GPIO%d  %ds", PIR_PIN, quiet_secs)
    local sw, sh = screen:measure_text(sub, { font_size = 32 })
    screen:text((W - sw) // 2, H - sh - 20, sub, { color = fg, font_size = 32 })
    screen:present()
end

local function close_screen()
    if screen then
        pcall(screen.close, screen)
        screen = nil
    end
end

local quiet_ms = 0
local clear_shown = false

while true do
    local lvl = gpio.get_level(PIR_PIN)
    tick = tick + 1

    -- debounce: only switch state after sustained level
    if lvl == state then
        pending = 0
        pending_lvl = nil
    else
        if pending_lvl == lvl then
            pending = pending + 1
        else
            pending_lvl = lvl
            pending = 1
        end
        if pending >= CONFIRM_SAMPLES then
            state = lvl
            pending = 0
            pending_lvl = nil
            onboard_set(0, lvl == 1 and 255 or 0, 0)
            write_state_file(state)
            print("[pir_daemon] state -> " .. (state == 1 and "MOTION" or "CLEAR"))
        end
    end

    if state == 1 then
        last_motion_tick = tick
        quiet_ms = 0
        clear_shown = false
        if tick % 4 == 0 then
            draw(1, 0)  -- live refresh while someone is present
        end
    else
        -- quiet period: hold CLEAR page briefly, then hand display back
        if screen then
            quiet_ms = quiet_ms + POLL_MS
            if clear_shown then
                if quiet_ms >= CLEAR_HOLD_MS then
                    close_screen()
                    clear_shown = false
                    quiet_ms = 0
                    print("[pir_daemon] display released to system UI")
                end
            elseif quiet_ms >= QUIET_MS then
                draw(0, QUIET_MS // 1000)
                clear_shown = true
                quiet_ms = 0
            end
        else
            quiet_ms = 0
            clear_shown = false
        end
    end

    delay.delay_ms(POLL_MS)
end
