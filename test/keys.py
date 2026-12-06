#!/usr/bin/env python3
# Type into the guest through QEMU's virtual keyboard (monitor "sendkey"),
# so the serial line stays output-only.
#   keys.py <monitor-socket> <serial-log> <seconds> <step>...
#   step = "wait:<text>" (in the serial log) | "type:<text>" (\t \r \b understood)
#          | "sleep:<seconds>" | "key:<qemu key names, space separated>" (up down esc end)
#          | "shot:<file.ppm>" (screenshot of the guest screen)
import socket, sys, time
mon, logp, secs = sys.argv[1], sys.argv[2], float(sys.argv[3]); steps = sys.argv[4:]
end = time.time() + secs
s = socket.socket(socket.AF_UNIX)
for _ in range(100):
    try: s.connect(mon); break
    except OSError: time.sleep(0.1)
s.settimeout(0.02)
connected = True
keepalive = False
def drain():
    if not connected: return
    if keepalive:
        # keep QEMU's main loop busy with us: a monitor client that typed
        # keys and then went quiet stalls the guest (timers, serial output)
        s.send(b"info status\n")
    try:
        while s.recv(65536): pass
    except Exception: pass
names = {' ':'spc','=':'equal','-':'minus','/':'slash','.':'dot',',':'comma',
         '\t':'tab','\r':'ret','\b':'backspace'}
def key(ch):
    if ch.isalpha() and ch.isupper(): k = 'shift-' + ch.lower()
    elif ch.isalnum(): k = ch
    else: k = names[ch]
    s.send(("sendkey %s\n" % k).encode()); time.sleep(0.03); drain()
def logtext():
    try: return open(logp, 'rb').read()
    except OSError: return b''
last_type = max([i for i, st in enumerate(steps) if st.split(':')[0] in ('type', 'key')] or [-1])
for i, st in enumerate(steps):
    kind, _, arg = st.partition(':')
    if kind == 'wait':
        mark = len(logtext())
        while arg.encode() not in logtext()[max(0, mark - 64):] and time.time() < end:
            drain(); time.sleep(0.2)
    elif kind == 'key':
        for k in arg.split():
            s.send(("sendkey %s\n" % k).encode()); time.sleep(0.15); drain()
        if i == last_type:
            keepalive = True
    elif kind == 'shot':
        s.send(("screendump %s\n" % arg).encode()); time.sleep(1.0); drain()
    elif kind == 'sleep':
        stop = time.time() + float(arg)
        while time.time() < stop: drain(); time.sleep(0.1)
    elif kind == 'type':
        for ch in arg.encode().decode('unicode_escape'): key(ch)
        if i == last_type:
            keepalive = True
while time.time() < end: drain(); time.sleep(0.2)
