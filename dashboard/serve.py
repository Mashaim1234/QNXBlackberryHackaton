#!/usr/bin/env python3
"""Local browser bridge for the existing QNX live console."""

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
from queue import Empty, Queue
import re
import signal
import subprocess
from threading import Lock, Thread
from time import monotonic


PROMPT = b"ipc> "
OS_BANNER = re.compile(rb"QNX \S+ 8\.0(?:[.\s])")
APP_EXIT = re.compile(rb"(?:^|\n)CGX_EXIT=(\d+)\r?\n")
STATUS = re.compile(r"^Speed (\d+) mm/s \| path (clear|blocked) \| last watchdog intervention: (.+)$", re.M)
DECISION = re.compile(r"^Command #(\d+) -> (.+)$", re.M)
PIDS = re.compile(r"Supervisor PID (\d+) \| producer PID (\d+)")
ACTION = re.compile(r"move [0-9]{1,10}|stop|tamper|expire|replay|timing")


class QnxConsole:
    def __init__(self, launch):
        self.process = subprocess.Popen(
            launch, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT, bufsize=0, start_new_session=True,
        )
        self.output = Queue()
        self.lock = Lock()
        self.buffer = b""
        self.started_app = False
        self.state = {"phase": "booting", "message": "Starting QNX in QEMU"}
        Thread(target=self._read_output, daemon=True).start()

    def _read_output(self):
        try:
            for chunk in iter(lambda: self.process.stdout.read(4096), b""):
                if self.state["phase"] == "booting":
                    print(chunk.decode(errors="replace"), end="", flush=True)
                self.output.put(chunk)
        finally:
            self.output.put(None)

    def _frame(self, timeout):
        until = monotonic() + timeout
        while PROMPT not in self.buffer:
            try:
                chunk = self.output.get(timeout=max(0, until - monotonic()))
            except Empty:
                return None
            if chunk is None:
                detail = self.buffer.decode(errors="replace").strip()
                exit_code = self.process.poll()
                description = (
                    "QNX console closed" if exit_code is None else
                    f"QNX console exited with code {exit_code}"
                )
                print(f"{description}\n{detail}", flush=True)
                self.state.update(
                    phase="closed",
                    message=description + ". See Ubuntu Terminal for output.",
                )
                return None
            self.buffer += chunk
            if not self.started_app and b"Startup complete" in self.buffer and OS_BANNER.search(self.buffer):
                self.process.stdin.write(
                    b"\nls -l /system/bin/chronoguard-x && /system/bin/chronoguard-x --ipc-live; "
                    b"printf '\\nCGX_EXIT=%s\\n' \"$?\"\n"
                )
                self.started_app = True
                self.state["message"] = "Launching ChronoGuard X on the QNX console"
            exited = APP_EXIT.search(self.buffer)
            if exited and PROMPT not in self.buffer:
                self.state.update(
                    phase="closed",
                    message=f"ChronoGuard X exited with code {exited[1].decode()}. See Ubuntu Terminal.",
                )
                return None
        frame, self.buffer = self.buffer.split(PROMPT, 1)
        text = frame.decode(errors="replace").replace("\r", "")
        pids = PIDS.search(text)
        if pids:
            self.state.update(supervisor=pids[1], producer=pids[2])
        return text

    def _exchange(self, command):
        self.process.stdin.write((command + "\n").encode("ascii"))
        reply = self._frame(3)
        if reply is None:
            if self.state["phase"] != "closed":
                self.state.update(phase="closed", message="The QNX console stopped responding.")
            raise RuntimeError(self.state["message"])
        return reply

    def status(self):
        with self.lock:
            if self.state["phase"] == "booting":
                if self._frame(0) is not None:
                    self.state.update(phase="ready")
                elif self.state["phase"] == "booting" and not self.started_app:
                    lines = self.buffer.decode(errors="replace").strip().splitlines()
                    if lines:
                        self.state["message"] = lines[-1][:150]
            if self.state["phase"] == "ready":
                live = STATUS.search(self._exchange("status"))
                if live is None:
                    raise RuntimeError("The QNX console returned an unexpected status.")
                self.state.update(speed=int(live[1]), path=live[2], watchdog=live[3])
            return self.state.copy()

    def command(self, command):
        with self.lock:
            if self.state["phase"] != "ready":
                raise RuntimeError("Wait for the QNX supervisor to connect.")
            reply = self._exchange(command)
        if command == "timing":
            return {"timing": [line for line in reply.strip().splitlines() if line != command]}
        return {"decisions": [
            {"sequence": sequence, "reason": reason}
            for sequence, reason in DECISION.findall(reply)
        ]}

    def close(self):
        with self.lock:
            if self.process.poll() is not None:
                return
            if self.state["phase"] == "ready":
                try:
                    self.process.stdin.write(b"quit\n")
                    self.process.wait(timeout=4)
                    return
                except (BrokenPipeError, subprocess.TimeoutExpired):
                    pass
            try:
                os.killpg(self.process.pid, signal.SIGTERM)
            except ProcessLookupError:
                return
            self.process.wait(timeout=5)


def handler_for(console, page, address):
    class DashboardHandler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def _send(self, status, body, kind="application/json"):
            self.send_response(status)
            self.send_header("Content-Type", kind + "; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                self.wfile.write(body)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def _json(self, status, data):
            self._send(status, json.dumps(data).encode("utf-8"))

        def do_GET(self):
            if self.headers.get("Host") != address:
                self._json(403, {"error": "Open the dashboard at http://" + address})
            elif self.path == "/":
                self._send(200, page, "text/html")
            elif self.path == "/status":
                try:
                    self._json(200, console.status())
                except (OSError, RuntimeError) as error:
                    self._json(503, {"error": str(error)})
            else:
                self._json(404, {"error": "Page not found."})

        def do_POST(self):
            if (
                self.headers.get("Host") != address
                or self.headers.get("Origin") != "http://" + address
                or self.headers.get_content_type() != "application/json"
            ):
                self._json(403, {"error": "Send commands from the local dashboard."})
                return
            if self.path != "/command":
                self._json(404, {"error": "Page not found."})
                return
            try:
                size = int(self.headers.get("Content-Length", "0"))
                if not 0 < size <= 256:
                    raise ValueError
                command = json.loads(self.rfile.read(size))["command"]
                if not isinstance(command, str) or not ACTION.fullmatch(command):
                    raise ValueError
                if command.startswith("move ") and int(command[5:]) > 0xFFFFFFFF:
                    raise ValueError
            except (ValueError, KeyError, TypeError):
                self._json(400, {"error": "Invalid dashboard command."})
                return
            try:
                self._json(200, console.command(command))
            except (OSError, RuntimeError) as error:
                self._json(503, {"error": str(error)})

    return DashboardHandler


def main():
    directory = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="Compiled ChronoGuard X QNX binary")
    parser.add_argument("--runner", type=Path, default=directory.parent / "qnx-smoke" / "run.sh")
    args = parser.parse_args()
    for path in (args.binary, args.runner):
        if not path.is_file():
            parser.error(f"File not found: {path}")

    address = "127.0.0.1:8765"
    page = (directory / "index.html").read_bytes()
    launch = ["bash", str(args.runner.resolve()), "--local-qemu-serial",
              str(args.binary.resolve())]
    console = QnxConsole(launch)
    try:
        with ThreadingHTTPServer(("127.0.0.1", 8765), handler_for(console, page, address)) as server:
            print(f"Open http://{address} in the Ubuntu browser. Press Ctrl+C here to stop.", flush=True)
            server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        console.close()


if __name__ == "__main__":
    main()
