"""Send one CLI prompt and print agent/chat related log lines."""
import sys, time, serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM25"
prompt = sys.argv[2] if len(sys.argv) > 2 else "你好，请用一句话介绍你自己"
secs = float(sys.argv[3]) if len(sys.argv) > 3 else 75

s = serial.Serial(port, 115200, timeout=1)
time.sleep(0.3)
s.reset_input_buffer()
s.write(("ask " + prompt + "\r\n").encode())
end = time.time() + secs
keys = ("agent", "out_message", "chat", "claw_core", "reply", "stage", "chat_view")
while time.time() < end:
    ln = s.readline().decode(errors="replace").rstrip()
    if any(k in ln for k in keys):
        print(ln, flush=True)
s.close()
