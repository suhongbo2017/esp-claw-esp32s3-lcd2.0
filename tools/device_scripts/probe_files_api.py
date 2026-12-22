import time, serial, threading, urllib.request
def probe():
    for path in ("/api/files?path=/static", "/api/status"):
        t0 = time.time()
        try:
            with urllib.request.urlopen("http://192.168.102.30" + path, timeout=12) as r:
                body = r.read(120)
            print(f"{path}: {r.status} {time.time()-t0:.1f}s {body[:80]!r}", flush=True)
        except Exception as e:
            print(f"{path}: ERR {time.time()-t0:.1f}s {e}", flush=True)
threading.Thread(target=probe, daemon=True).start()
s = serial.Serial("COM25", 115200, timeout=1)
time.sleep(0.3); s.reset_input_buffer()
end = time.time() + 18
while time.time() < end:
    ln = s.readline().decode(errors="replace").rstrip()
    if any(k in ln for k in ("http", "HTTP", "E (", "W (")) and "climate" not in ln:
        print("DEV:", ln, flush=True)
s.close()
