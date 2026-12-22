import time, serial
s = serial.Serial("COM25", 115200, timeout=1)
time.sleep(0.3); s.reset_input_buffer()
end = time.time() + 70
while time.time() < end:
    ln = s.readline().decode(errors="replace").rstrip()
    if "mem:" in ln or "memory monitor" in ln:
        print(ln, flush=True)
s.close()
