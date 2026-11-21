-- AHT25 / AHT20 temperature + humidity daemon (I2C, addr 0x38)
-- Publishes "temp,humidity" to /fatfs/static/climate.txt for the System UI.
local i2c = require("i2c")
local delay = require("delay")

local ADDR = 0x38
local OUT_PATH = "/fatfs/static/climate.txt"
local PERIOD_MS = 15000
local PIN_CANDIDATES = { { 10, 11 }, { 11, 10 } } -- {sda, scl} candidates

local function log(msg)
    print("[climate] " .. msg)
end

local function open_bus()
    for _, pins in ipairs(PIN_CANDIDATES) do
        local ok, bus = pcall(i2c.new, 1, pins[1], pins[2], 100000)
        if ok then
            local ok_scan, addrs = pcall(function() return bus:scan() end)
            local found = false
            if ok_scan then
                for _, a in ipairs(addrs) do
                    if a == ADDR then found = true end
                end
            end
            if found then
                log(string.format("found AHT at 0x%02X on sda=%d scl=%d", ADDR, pins[1], pins[2]))
                return bus, bus:device(ADDR)
            end
            pcall(bus.close, bus)
        end
    end
    return nil, nil
end

local function write_out(text)
    local f = io.open(OUT_PATH, "w")
    if f then
        f:write(text)
        f:close()
    end
end

local function aht_init(dev)
    pcall(function() dev:write({ 0xBE, 0x08, 0x00 }) end) -- calibrate
    delay.delay_ms(50)
end

local function read_sensor(dev)
    -- trigger measurement
    dev:write({ 0xAC, 0x33, 0x00 })
    delay.delay_ms(90)

    local raw = dev:read(7)
    local b = { string.byte(raw, 1, 7) }
    if not b[1] then return nil end
    -- b[1] status, b[2..7] data
    local hum_raw = b[2] * 4096 + b[3] * 16 + (b[4] // 16)
    local t_raw = (b[4] % 16) * 65536 + b[5] * 256 + b[6]
    local humidity = hum_raw * 100.0 / 1048576.0
    local temp = t_raw * 200.0 / 1048576.0 - 50.0
    if humidity < 0 or humidity > 100 or temp < -40 or temp > 125 then
        return nil
    end
    return temp, humidity
end

local bus, dev = open_bus()
if not bus then
    log("AHT25 not found on GPIO10/11, exiting")
    write_out("--,-")
    return
end

aht_init(dev)
log("started")

local fails = 0
while true do
    local ok, temp, hum = pcall(read_sensor, dev)
    if ok and temp then
        write_out(string.format("%.1f,%.1f", temp, hum))
        print(string.format("[climate] %.1f C  %.1f %%", temp, hum))
        fails = 0
    else
        fails = fails + 1
        print("[climate] read failed: " .. tostring(temp))
        if fails >= 5 then
            -- try to recover the bus
            pcall(dev.close, dev)
            pcall(bus.close, bus)
            bus, dev = open_bus()
            if not bus then
                log("sensor lost, exiting")
                write_out("--,-")
                return
            end
            aht_init(dev)
            fails = 0
        end
    end
    delay.delay_ms(PERIOD_MS)
end
