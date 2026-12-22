"""Dump raw serial output for N seconds."""
import sys, time, serial
port = sys.argv[1] if len(sys.argv) > 1 else "COM25"
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 15
s = serial.Serial(port, 115200, timeout=1)
time.sleep(0.3)
s.reset_input_buffer()
s.write(b"\r\n")
end = time.time() + secs
while time.time() < end:
    data = s.readline().decode(errors="replace").rstrip()
    if data:
        print(data, flush=True)
s.close()
