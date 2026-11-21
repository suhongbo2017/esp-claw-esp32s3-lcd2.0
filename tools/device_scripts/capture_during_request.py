"""Fire one HTTP request while dumping all serial output (diagnose hangs)."""
import sys, threading, time, urllib.request, serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM25"
url = sys.argv[2] if len(sys.argv) > 2 else "http://192.168.102.30/api/files?path=/static"

def probe():
    t0 = time.time()
    try:
        with urllib.request.urlopen(url, timeout=10) as r:
            print(f"HTTP {r.status} in {time.time()-t0:.1f}s", flush=True)
    except Exception as e:
        print(f"HTTP ERR after {time.time()-t0:.1f}s: {e}", flush=True)

s = serial.Serial(port, 115200, timeout=0.5)
time.sleep(0.5)
s.reset_input_buffer()
threading.Timer(1.5, probe).start()
end = time.time() + 16
while time.time() < end:
    ln = s.readline().decode(errors="replace").rstrip()
    if ln:
        print(ln, flush=True)
s.close()
