import time, serial
s = serial.Serial("COM25", 115200, timeout=1)
time.sleep(0.3); s.reset_input_buffer()
end = time.time() + 20
while time.time() < end:
    ln = s.readline().decode(errors="replace").rstrip()
    if any(k in ln for k in ("httpd", "http_server", "register", "uri", "handler", "E (")):
        print(ln, flush=True)
s.close()
