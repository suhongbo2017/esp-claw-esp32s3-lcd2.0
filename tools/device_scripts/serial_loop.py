import time, serial

PATH = "/system/skills/builtin_lua_modules/scripts/builtin/test/display_color_bars.lua"
s = serial.Serial("COM25", 115200, timeout=1)
time.sleep(0.5)
s.reset_input_buffer()
for i in range(10):
    s.write(("lua --run --path " + PATH + "\r\n").encode())
    time.sleep(6)
    out = s.read(20000).decode(errors="replace")
    line = [l for l in out.splitlines() if "PASS" in l or "SKIP" in l or "failed" in l]
    print(f"round {i+1}: {line[-1] if line else '(no result line)'}", flush=True)
s.close()
print("done")
