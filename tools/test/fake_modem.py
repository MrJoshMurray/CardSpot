# A minimal MMDVM modem (protocol 1) on a pseudo-terminal, for testing the app without hardware.
import os, pty, sys, time, tty, select
link = sys.argv[1]
master, slave = pty.openpty()
tty.setraw(slave)
name = os.ttyname(slave)
if os.path.lexists(link): os.remove(link)
os.symlink(name, link)
print("fake modem on", name, "->", link, flush=True)
buf = b""
mode = 0
def send(b): os.write(master, bytes(b))
while True:
    r, _, _ = select.select([master], [], [], 0.5)
    if not r: continue
    try:
        buf += os.read(master, 1024)
    except OSError:
        time.sleep(0.2); continue
    while len(buf) >= 3:
        if buf[0] != 0xE0: buf = buf[1:]; continue
        n = buf[1]
        if len(buf) < n: break
        frame, buf = buf[:n], buf[n:]
        cmd = frame[2]
        if cmd == 0x00:
            desc = b"FakeHS_Hat-v1.0 (test)"
            send([0xE0, 4 + len(desc), 0x00, 0x01]); send(desc)
        elif cmd == 0x01:
            send([0xE0, 13, 0x01, 0x02, mode, 0x00, 10, 10, 10, 10, 10, 10, 10])
        elif cmd == 0x03:
            mode = frame[3]; send([0xE0, 4, 0x70, cmd])
        else:
            send([0xE0, 4, 0x70, cmd])
