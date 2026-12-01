#!/usr/bin/env python3
"""Recadeiro do claude-hud.

Recebe os eventos dos hooks do Claude Code de qualquer máquina e os entrega à
placa, que fica ligada só ao Wi-Fi.

  POST /events   uma linha por evento: "<ms> <origem> <estado> <id> [detalhes]"
  GET  /stream   eventos em Server-Sent Events: "data: <origem> <estado> <id> [detalhes]"
  GET  /healthz  sem autenticação

As duas primeiras rotas pedem "Authorization: Bearer <RELAY_TOKEN>".

Os detalhes são itens "chave=valor" e, por último, "| texto": o que a sessão
faz ou pergunta. O estado "info" só atualiza os detalhes de uma sessão aberta.

Quem se conecta em /stream recebe primeiro "data: reset" e o estado atual de
cada sessão, com os detalhes, e depois os eventos conforme chegam.
"""

import hmac
import os
import queue
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

STATES = {"start", "idle", "thinking", "working", "waiting", "done", "end", "info"}
SOURCES = {"pc", "cloud", "phone"}

# Mesmo prazo em que a placa dá uma sessão como morta.
STALE_SECONDS = 30 * 60
# A comemoração só vale para quem acabou de terminar.
DONE_SECONDS = 20
# Por quanto tempo um evento atrasado de uma sessão encerrada ainda é barrado.
TOMBSTONE_SECONDS = 60
PING_SECONDS = 15
MAX_BODY = 1024
MAX_ID = 11
MAX_VALUE = 19
MAX_TEXT = 100
MAX_AGENTS = 99


def parse_details(rest):
    """Separa o que vem depois do id em itens, variação de subagentes e texto.

    O texto é None quando a linha não traz a barra: o anterior continua valendo.
    """
    head, bar, tail = f" {rest} ".partition(" | ")
    fields, agents = {}, None
    for item in head.split():
        key, equals, value = item.partition("=")
        if not equals or len(key) != 1 or not key.islower() or not value:
            continue
        if key == "a":
            # Subagentes: um total, ou um a mais ou a menos.
            if value in ("+1", "-1") or value.isdigit():
                agents = value
        elif key in ("c", "l"):
            # Percentuais: contexto e limite de uso de 5 horas.
            if value.isdigit() and int(value) <= 100:
                fields[key] = value
        elif key == "u":
            # Custo, em centavos.
            if value.isdigit() and len(value) <= 9:
                fields[key] = value
        else:
            # O resto passa como veio, projeto e tipo de trabalho entre eles:
            # uma chave nova no hook não pede versão nova do recadeiro.
            fields[key] = value[:MAX_VALUE]
    return fields, agents, tail.strip()[:MAX_TEXT] if bar else None


class Session:
    """O que o recadeiro guarda de uma sessão aberta."""

    def __init__(self, state, stamp, now):
        self.state = state
        self.stamp = stamp  # ms do emissor, no último evento de estado
        self.changed = now  # quando entrou no estado atual
        self.updated = now  # último evento recebido
        self.fields = {}
        self.agents = 0
        self.text = ""

    def count_agents(self, change):
        if change == "+1":
            self.agents = min(self.agents + 1, MAX_AGENTS)
        elif change == "-1":
            self.agents = max(self.agents - 1, 0)
        elif change is not None:
            self.agents = min(int(change), MAX_AGENTS)

    def details(self):
        items = [f"{key}={value}" for key, value in sorted(self.fields.items())]
        if self.agents:
            items.append(f"a={self.agents}")
        if self.text:
            items.append(f"| {self.text}")
        return "".join(f" {item}" for item in items)


class Hub:
    """Estado das sessões e entrega dos eventos a quem está ouvindo."""

    def __init__(self, clock=time.time):
        self._clock = clock
        self._lock = threading.Lock()
        self._sessions = {}  # (origem, id) -> Session
        self._ended = {}  # (origem, id) -> (ms do emissor, quando encerrou)
        self._listeners = set()

    def publish(self, line):
        """Registra um evento. Devolve False quando a linha é inválida."""
        parts = line.split(maxsplit=4)
        if len(parts) < 4 or not parts[0].isdigit():
            return False
        stamp, source, state, session = int(parts[0]), parts[1], parts[2], parts[3][:MAX_ID]
        if source not in SOURCES or state not in STATES:
            return False
        fields, agents, text = parse_details(parts[4] if len(parts) > 4 else "")

        now = self._clock()
        key = (source, session)
        with self._lock:
            self._prune(now)
            current = self._sessions.get(key)

            if state == "info":
                # Medidas não têm ordem que importe, e não abrem sessão.
                if not current:
                    return True
                current.updated = now
            else:
                # Os hooks rodam em paralelo e podem chegar fora de ordem. Vale
                # a hora de quem emitiu; o que chega atrasado é descartado.
                if current and stamp < current.stamp:
                    return True
                if key in self._ended and stamp <= self._ended[key][0]:
                    return True

                if state == "end":
                    self._sessions.pop(key, None)
                    self._ended[key] = (stamp, now)
                    self._send(f"{source} end {session}")
                    return True

                starting = state == "start"
                if starting:
                    state = "idle"
                if not current:
                    current = self._sessions[key] = Session(state, stamp, now)
                elif current.state != state:
                    current.state = state
                    current.changed = now
                current.stamp = stamp
                current.updated = now
                if starting:
                    current.agents = 0

            current.fields.update(fields)
            current.count_agents(agents)
            if text is not None:
                current.text = text

            # A placa recebe o que mudou neste evento, não a sessão inteira.
            items = [f"{name}={value}" for name, value in fields.items()]
            if agents is not None:
                items.append(f"a={agents}")
            if text is not None:
                items.append(f"| {text}".rstrip())
            self._send(" ".join([source, state, session] + items))
        return True

    def _send(self, event):
        for listener in list(self._listeners):
            try:
                listener.put_nowait(event)
            except queue.Full:
                self._listeners.discard(listener)

    def subscribe(self):
        """Devolve a fila de um novo ouvinte, já com o estado atual."""
        listener = queue.Queue(maxsize=256)
        now = self._clock()
        with self._lock:
            self._prune(now)
            listener.put_nowait("reset")
            for (source, session), current in sorted(self._sessions.items()):
                state = current.state
                if state == "done" and now - current.changed > DONE_SECONDS:
                    state = "idle"
                listener.put_nowait(f"{source} {state} {session}{current.details()}")
            self._listeners.add(listener)
        return listener

    def unsubscribe(self, listener):
        with self._lock:
            self._listeners.discard(listener)

    def _prune(self, now):
        for key in [k for k, v in self._sessions.items() if now - v.updated > STALE_SECONDS]:
            del self._sessions[key]
        for key in [k for k, v in self._ended.items() if now - v[1] > TOMBSTONE_SECONDS]:
            del self._ended[key]


def make_handler(hub, token):
    class Handler(BaseHTTPRequestHandler):
        server_version = "claude-hud-relay"

        def log_message(self, *_args):
            pass

        def _authorized(self):
            given = self.headers.get("Authorization", "")
            return hmac.compare_digest(given.encode(), f"Bearer {token}".encode())

        def _reply(self, status, body=b""):
            self.send_response(status)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path == "/healthz":
                self._reply(200, b"ok\n")
            elif self.path != "/stream":
                self._reply(404)
            elif not self._authorized():
                self._reply(401)
            else:
                self._stream()

        def do_POST(self):
            if self.path != "/events":
                self._reply(404)
                return
            if not self._authorized():
                self._reply(401)
                return
            try:
                length = int(self.headers.get("Content-Length", ""))
            except ValueError:
                self._reply(411)
                return
            if length > MAX_BODY:
                self._reply(413)
                return
            lines = self.rfile.read(length).decode("utf-8", "replace").splitlines()
            lines = [line for line in lines if line.strip()]
            accepted = [hub.publish(line) for line in lines]
            self._reply(204 if accepted and all(accepted) else 400)

        def _stream(self):
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            listener = hub.subscribe()
            try:
                while True:
                    try:
                        chunk = f"data: {listener.get(timeout=PING_SECONDS)}\n\n"
                    except queue.Empty:
                        chunk = ": ping\n\n"
                    self.wfile.write(chunk.encode())
                    self.wfile.flush()
            except OSError:
                pass
            finally:
                hub.unsubscribe(listener)

    return Handler


def main():
    token = os.environ.get("RELAY_TOKEN", "")
    if len(token) < 32:
        raise SystemExit("RELAY_TOKEN precisa ter ao menos 32 caracteres")
    port = int(os.environ.get("PORT", "8787"))
    server = ThreadingHTTPServer(("0.0.0.0", port), make_handler(Hub(), token))
    server.daemon_threads = True
    server.serve_forever()


if __name__ == "__main__":
    main()
