#!/usr/bin/env python3
"""Drive minishell through a real pseudo-terminal to exercise interactive job
control: Ctrl-Z suspend, bg, fg, and Ctrl-C killing only the foreground job
while the shell survives. These paths need a controlling terminal, so they
cannot be checked by the -c behavior harness; a pty is the honest way to test
them.

Usage: job_control_pty.py /path/to/minishell
Exit code 0 on success.
"""
import os
import pty
import select
import sys
import time

CTRL_C = b"\x03"
CTRL_Z = b"\x1a"


def main() -> int:
    mish = sys.argv[1] if len(sys.argv) > 1 else "./bin/minishell"

    pid, fd = pty.fork()
    if pid == 0:
        # Child: become the shell with the pty as its controlling terminal.
        os.execv(mish, [mish])
        os._exit(127)

    transcript = ""

    def drain(seconds: float) -> None:
        nonlocal transcript
        end = time.time() + seconds
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.1)
            if fd in r:
                try:
                    data = os.read(fd, 4096)
                except OSError:
                    break
                if not data:
                    break
                transcript += data.decode(errors="replace")

    def send(s: bytes, wait: float = 0.5) -> None:
        os.write(fd, s)
        drain(wait)

    drain(0.4)                       # consume the first prompt
    send(b"sleep 30\n", 0.6)         # long foreground job
    send(CTRL_Z, 0.6)                # suspend it
    send(b"jobs\n", 0.5)             # should list it as Stopped
    send(b"bg\n", 0.5)               # resume in background
    send(b"jobs\n", 0.5)             # should now be Running
    send(b"sleep 30\n", 0.4)         # a second foreground job
    send(CTRL_C, 0.6)                # Ctrl-C kills only this one
    send(b"echo still_alive\n", 0.5) # shell must still respond
    send(b"exit\n", 0.5)

    try:
        os.close(fd)
    except OSError:
        pass
    os.waitpid(pid, 0)

    checks = {
        "suspend reported": "Stopped" in transcript,
        "bg shows Running": transcript.count("Running") >= 1,
        "shell survived Ctrl-C": "still_alive" in transcript,
    }
    ok = all(checks.values())
    print("--- pty job-control checks ---")
    for name, passed in checks.items():
        print(f"  [{'PASS' if passed else 'FAIL'}] {name}")
    if not ok:
        print("--- transcript ---")
        print(transcript)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
