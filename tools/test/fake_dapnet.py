# Test only: a DAPNET core on 127.0.0.1:43434. It accepts any login, sends the time sync and a schedule with every
# slot free, then one alphanumeric page to RIC 2504.
import socket, sys, time
RIC = int(sys.argv[1]) if len(sys.argv) > 1 else 2504
TEXT = sys.argv[2] if len(sys.argv) > 2 else "Hello from the fake DAPNET"
srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", 43434)); srv.listen(1)
print("fake DAPNET core on 127.0.0.1:43434", flush=True)
while True:
    conn, addr = srv.accept()
    conn.settimeout(0.5)
    def read():
        try:
            data = conn.recv(1024)
            if data: print("got:", data.decode(errors="replace").strip(), flush=True)
            return data
        except socket.timeout:
            return b""
    read()                                   # the login line
    for line in ("2:%08X\r\n" % int(time.time()), "4:0123456789ABCDEF\r\n",
                 "#00 6:1:%X:3:%s\r\n" % (RIC, TEXT)):
        time.sleep(1.0); conn.sendall(line.encode()); print("sent:", line.strip(), flush=True); read()
    while True:
        try:
            if not conn.recv(1024): break
        except socket.timeout:
            pass
        except OSError:
            break
