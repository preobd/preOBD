#!/usr/bin/env python3
"""Raw serial pipe for webapp_usb.js: base64 lines in and out, on one port.

Prints "UP" when the port opens and "DOWN" when it goes away (the board
restarting), and reopens it by itself. --esp32 is for a DevKitC's UART port:
it opens with DTR/RTS released, then resets the board once.
"""
import base64
import sys
import threading
import time

import serial

port, link = sys.argv[1], None


def say(text):
    sys.stdout.write(text + "\n")
    sys.stdout.flush()


def writer():
    for line in sys.stdin:
        try:
            link.write(base64.b64decode(line))
        except Exception:   # the board is restarting: the bytes are lost, as over the real link
            pass
    sys.exit(0)


threading.Thread(target=writer, daemon=True).start()
while True:
    try:
        if "--esp32" in sys.argv:
            s = serial.Serial(baudrate=115200, timeout=0.02)
            s.port, s.dtr, s.rts = port, False, False
            s.open()
            s.rts = True    # EN low
            time.sleep(0.1)
            s.rts = False
            link = s
        else:
            link = serial.Serial(port, 115200, timeout=0.02)
        say("UP")
        while True:
            data = link.read(4096)
            if data:
                say(base64.b64encode(data).decode())
    except (OSError, serial.SerialException):
        if link:
            say("DOWN")
        link = None
        time.sleep(0.2)
