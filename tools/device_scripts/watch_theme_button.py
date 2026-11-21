"""Watch COM25 for theme-button activity."""
import time, sys, serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM25"
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 40

s = serial.Serial(port, 115200, timeout=1)
time.sleep(0.3)
s.reset_input_buffer()
end = time.time() + secs
while time.time() < end:
    ln = s.readline().decode(errors="replace").strip()
    if any(k in ln for k in ("theme button", "flip clock theme", "home reload", "Reload")):
        print(ln, flush=True)
s.close()
