#!/usr/bin/env python3
"""A serial port in front of the virtual radio's TCP terminal: pty_port.py PORT prints the path to give the app."""
import os
import select
import socket
import sys
import termios
import tty

near, far = os.openpty()
tty.setraw(near, termios.TCSANOW)
tty.setraw(far, termios.TCSANOW)
radio = socket.create_connection(("127.0.0.1", int(sys.argv[1])))
print(os.ttyname(far), flush=True)
while True:
    ready = select.select([near, radio], [], [])[0]
    if near in ready:
        radio.sendall(os.read(near, 4096))
    if radio in ready:
        data = radio.recv(4096)
        if not data:
            sys.exit("the virtual radio closed the connection")
        os.write(near, data)
