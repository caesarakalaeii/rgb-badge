"""The probe's Wi-Fi console: net.py ADDRESS SECONDS [COMMAND]

Sends COMMAND (for example p, or r2), then prints what the probe says for
SECONDS. The address is in every report line the probe prints over USB.
"""
import socket, sys, time

address, seconds, command = sys.argv[1], float(sys.argv[2]), "".join(sys.argv[3:])
s = socket.create_connection((address, 23), timeout=5)
s.sendall(command.encode())
s.settimeout(0.5)
end = time.time() + seconds
while time.time() < end:
    try:
        data = s.recv(4096)
    except socket.timeout:
        continue
    if not data:
        break
    sys.stdout.write(data.decode(errors="replace"))
    sys.stdout.flush()
