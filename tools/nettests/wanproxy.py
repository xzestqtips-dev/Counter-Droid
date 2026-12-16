# Lossy/delayed UDP proxy that also counts bytes.
# usage: wanproxy.py LOSS(0..1) ONEWAY_DELAY_MS JITTER_MS LISTEN_PORT SECONDS [GAME_PORT]
import socket, threading, random, sys, time
loss = float(sys.argv[1]); delay = float(sys.argv[2]) / 1000; jit = float(sys.argv[3]) / 1000
lport = int(sys.argv[4]); secs = float(sys.argv[5]); gport = int(sys.argv[6]) if len(sys.argv) > 6 else 40000
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", lport)); s.settimeout(0.2)
ups = {}; lock = threading.Lock(); st = {"up": 0, "down": 0, "upn": 0, "downn": 0}
def fwd(sock, data, addr, key):
    st[key] += len(data); st[key + "n"] += 1
    if random.random() < loss: return
    threading.Timer(delay + random.random() * jit, lambda: sock.sendto(data, addr)).start()
def up_reader(us, client):
    while True:
        try: data, _ = us.recvfrom(65535)
        except: return
        fwd(s, data, client, "down")
end = time.time() + secs
while time.time() < end:
    try: data, client = s.recvfrom(65535)
    except socket.timeout: continue
    with lock:
        if client not in ups:
            us = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); us.bind(("127.0.0.1", 0)); ups[client] = us
            threading.Thread(target=up_reader, args=(us, client), daemon=True).start()
    fwd(ups[client], data, ("127.0.0.1", gport), "up")
print("client->host %.1f KB/s (%d pkts)   host->client %.1f KB/s (%d pkts)" %
      (st["up"] / secs / 1024, st["upn"], st["down"] / secs / 1024, st["downn"]))
