"""Drive the pinned Spike debugger one checkpoint at a time on Linux."""

from contextlib import contextmanager
import os
import re
import shlex
import socket
import subprocess
import time

from proof.run import HTIF_WARNING, TIMEOUT_SECONDS


SPIKE_FLAGS = ("--isa=rv32i", "--priv=m", "-p1", "-m0x80000000:0x20000", "-d")
PROMPT = re.compile(rb"(?:^|(?<=\n)): ")
WORD = re.compile(rb"0x[0-9a-f]{8}\n")


class Debugger:
    def __init__(self, connection, transcript, commands):
        self.connection = connection
        self.transcript = transcript
        self.commands = commands
        self.buffer = b""
        self.deadline = time.monotonic() + TIMEOUT_SECONDS

    def set_timeout(self):
        remaining = self.deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError("Spike debugger deadline exceeded")
        self.connection.settimeout(remaining)

    def receive(self):
        self.set_timeout()
        chunk = self.connection.recv(65536)
        self.transcript.write(chunk)
        return chunk

    def response(self):
        while not (match := PROMPT.search(self.buffer)):
            chunk = self.receive()
            if not chunk:
                raise ValueError(f"missing Spike debugger prompt after {self.buffer[:160]!r}")
            self.buffer += chunk
        output, self.buffer = self.buffer[:match.start()], self.buffer[match.end():]
        return output

    def send(self, commands):
        script = "\n".join(commands) + "\n"
        self.commands.write(script)
        self.commands.flush()
        self.set_timeout()
        self.connection.sendall(script.encode("ascii"))

    def expect(self, command, expected):
        self.send([command])
        if (output := self.response()) != expected:
            raise ValueError(f"unexpected Spike output for {command!r}: {output!r}; expected {expected!r}")

    def words(self, commands):
        self.send(commands)
        values = []
        for command in commands:
            output = self.response()
            if not WORD.fullmatch(output):
                raise ValueError(f"unexpected Spike output for {command!r}: {output!r}")
            values.append(int(output, 16))
        return values


@contextmanager
def open_debugger(spike, work):
    args = [spike, *SPIKE_FLAGS, "fixture.elf"]
    with (work / "commands.txt").open("a", encoding="utf-8") as log:
        log.write(shlex.join(args) + "\n")
        log.write(shlex.join([spike, *SPIKE_FLAGS, "--debug-cmd=debugger.txt", "fixture.elf"]) + "\n")

    # Spike reads interactive commands from descriptor 2, so it needs a
    # bidirectional channel. Save the commands as a regular --debug-cmd replay.
    parent, child = socket.socketpair()
    stdout_path = work / "spike.stdout"
    with (parent, child, stdout_path.open("wb") as stdout,
          (work / "spike.stderr").open("wb") as transcript,
          (work / "debugger.txt").open("w", encoding="ascii") as commands):
        process = subprocess.Popen(args, cwd=work, stdin=subprocess.DEVNULL, stdout=stdout, stderr=child,
                                   env={**os.environ, "LC_ALL": "C"})
        child.close()
        debugger = Debugger(parent, transcript, commands)
        try:
            banner = debugger.response()
            if banner not in (b"", HTIF_WARNING.encode("ascii") + b"\n"):
                raise ValueError(f"unexpected Spike startup output: {banner!r}")
            yield debugger
            debugger.send(["quit"])
            extra = debugger.buffer + debugger.receive()
            if extra:
                raise ValueError(f"unexpected Spike output after quit: {extra!r}")
            if process.wait(timeout=max(0, debugger.deadline - time.monotonic())):
                raise ValueError(f"Spike exited with status {process.returncode}")
            if stdout_path.stat().st_size:
                raise ValueError(f"unexpected Spike stdout; see {stdout_path}")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
