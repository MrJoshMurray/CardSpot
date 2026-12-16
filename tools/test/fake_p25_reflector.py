# Test only: a P25 reflector on 127.0.0.1:41000. It answers the gateway's polls, then sends one group call
# (LDU1/LDU2 records, silent audio) from SRC to TG and a terminator.
import socket, sys, time
SRC = int(sys.argv[1]) if len(sys.argv) > 1 else 2340006
TG = int(sys.argv[2]) if len(sys.argv) > 2 else 10200
LENGTHS = {0x62: 22, 0x63: 14, 0x6A: 16, 0x6B: 22, 0x6C: 14, 0x73: 16}
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("127.0.0.1", 41000))
s.settimeout(0.5)
print("fake P25 reflector on 127.0.0.1:41000", flush=True)
peer = None; first = None; sent = False
def record(t):
    r = bytearray(LENGTHS.get(t, 17)); r[0] = t
    if t == 0x64: r[1] = 0x00                                    # LCF: group
    if t == 0x65: r[1:4] = TG.to_bytes(3, "big")
    if t == 0x66: r[1:4] = SRC.to_bytes(3, "big")
    return bytes(r)
while True:
    try:
        data, addr = s.recvfrom(1024)
        if data and data[0] == 0xF0:
            if peer is None: print("poll from", addr, data[1:].decode(errors="replace").strip(), flush=True)
            peer = addr; s.sendto(data, addr)
            first = first or time.time()
        elif data:
            print("got record 0x%02X" % data[0], flush=True)
    except socket.timeout:
        pass
    if peer and not sent and time.time() - first > 2:
        for sf in range(12):
            for t in list(range(0x62, 0x6B)) + list(range(0x6B, 0x74)):
                s.sendto(record(t), peer); time.sleep(0.02)
        s.sendto(bytes([0x80] + [0] * 16), peer)
        print("sent a call from", SRC, "to TG", TG, flush=True); sent = True
