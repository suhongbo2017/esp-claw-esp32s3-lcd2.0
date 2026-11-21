import sys, time, serial

args = sys.argv[1:]
wait = 20.0
if args and args[-1].replace(".", "", 1).isdigit():
    wait = float(args[-1])
    args = args[:-1]
cmd = " ".join(args)
s = serial.Serial("COM25", 115200, timeout=1)
time.sleep(0.5)
s.reset_input_buffer()
s.write((cmd + "\r\n").encode())
time.sleep(wait)
print(s.read(40000).decode(errors="replace"))
s.close()
