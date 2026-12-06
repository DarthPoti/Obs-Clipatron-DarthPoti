#!/usr/bin/env python3
# Clipatron by DarthPoti - servidor de chat falso para las pruebas
# Ritmo normal de 1 mensaje/s durante 70 s y despues un pico de risas.
# Copyright (C) 2026 DarthPoti
# SPDX-License-Identifier: GPL-3.0-or-later
import socket, sys, time
port = int(sys.argv[1]) if len(sys.argv) > 1 else 16667
srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", port)); srv.listen(1)
c, _ = srv.accept()
data = c.recv(4096).decode()
chan = data.split("JOIN ")[1].split()[0] if "JOIN " in data else "#prueba"
c.sendall(f":justinfan!justinfan@justinfan.tmi.twitch.tv JOIN {chan}\r\n".encode())
def msg(t): c.sendall(f":ana!ana@ana.tmi.twitch.tv PRIVMSG {chan} :{t}\r\n".encode())
for i in range(70):
    msg(f"hola {i}"); time.sleep(1)
for i in range(40):
    msg("KEKW" if i % 2 else "jajajaja"); time.sleep(0.1)
time.sleep(15)
c.close()
