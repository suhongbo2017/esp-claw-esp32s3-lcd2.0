import sys, time, serial
cmd = "lua --job be302286"
s = serial.Serial("COM25", 115200, timeout=1)
time.sleep(0.3); s.reset_input_buffer()
s.write((cmd + "\r\n").encode())
time.sleep(6)
print(s.read(20000).decode(errors="replace"))
s.close()
