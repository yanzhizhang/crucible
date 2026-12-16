"""Stand-in for chrono: accept PM's signal connection(s) on TCP (--ip/--port, sandbox netns) or a unix socket (--uds, pmhost),
read everything, never reply.
Every recv chunk -> <out>: int64 ns since sink start, int32 connection id, int32 length, bytes. Summary -> <log> on exit."""
import argparse, os, signal, socket, struct, sys, threading, time
ap = argparse.ArgumentParser(); ap.add_argument('--ip'); ap.add_argument('--port', type=int); ap.add_argument('--uds'); ap.add_argument('--out'); ap.add_argument('--log')
a = ap.parse_args()
t0 = time.monotonic_ns(); lock = threading.Lock(); out = open(a.out, 'wb'); stat = {'conns': 0, 'bytes': 0, 'chunks': 0}
def log(msg):
    with open(a.log, 'a') as f: f.write(f'{(time.monotonic_ns() - t0) / 1e9:10.3f} {msg}\n')
def serve(c, cid):
    log(f'conn {cid} open'); n = 0
    while True:
        try: b = c.recv(1 << 16)
        except OSError as e: log(f'conn {cid} error {e}'); break
        if not b: break
        n += len(b)
        with lock:
            out.write(struct.pack('<qii', time.monotonic_ns() - t0, cid, len(b))); out.write(b)
            stat['bytes'] += len(b); stat['chunks'] += 1
    log(f'conn {cid} closed after {n} bytes')
def stop(*_):
    with lock: out.flush()
    log(f"exit: {stat['conns']} connections, {stat['chunks']} chunks, {stat['bytes']} bytes"); sys.exit(0)
signal.signal(signal.SIGTERM, stop)
if a.uds:
    if os.path.exists(a.uds): os.unlink(a.uds)
    s = socket.socket(socket.AF_UNIX); s.bind(a.uds); s.listen(8); log(f'listening on {a.uds}')
else:
    s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind((a.ip, a.port)); s.listen(8); log(f'listening on port {a.port}')
while True:
    c, _ = s.accept(); stat['conns'] += 1
    threading.Thread(target=serve, args=(c, stat['conns']), daemon=True).start()
