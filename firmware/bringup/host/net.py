"""The probe's console from the PC: net.py ADDRESS|PORT SECONDS [COMMAND]

Sends COMMAND (for example p, or r2), then prints what the probe says for
SECONDS. Over Wi-Fi give the board's address, which is in every report line
it prints; over USB give the serial port, for example /dev/ttyACM0.
"""
import sys, time
import serial

target, seconds, command = sys.argv[1], float(sys.argv[2]), "".join(sys.argv[3:])
url = target if target.startswith("/dev/") else f"socket://{target}:23"
s = serial.serial_for_url(url, 115200, timeout=0.5)
time.sleep(0.3)  # a USB port that was just opened drops what is written at once
s.write(command.encode())
end = time.time() + seconds
while time.time() < end:
    sys.stdout.write(s.read(4096).decode(errors="replace"))
    sys.stdout.flush()
