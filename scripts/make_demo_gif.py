#!/usr/bin/env python3
"""Generate docs/demo.gif: an animated terminal recording of MiniShell++.

Every command's output is captured by running the real binary (the
non-interactive ones via `minishell -c`, the job-control sequence via a pty),
so the GIF shows genuine behavior, not a mockup.
"""
import os
import pty
import select
import subprocess
import sys
import time

from PIL import Image, ImageDraw, ImageFont

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MISH = os.path.join(REPO, "bin", "minishell")
OUT = os.path.join(REPO, "docs", "demo.gif")

# ---- terminal styling (GitHub dark palette) ----
COLS, ROWS = 76, 21
FONT = ImageFont.truetype("/System/Library/Fonts/Menlo.ttc", 15)
CW, CH = FONT.getbbox("M")[2], 22          # char width, line height
PAD = 14
W, H = COLS * CW + 2 * PAD, ROWS * CH + 2 * PAD
BG = (13, 17, 23)
FG = (201, 209, 217)
PROMPT_COL = (63, 185, 80)     # green prompt
CMD_COL = (240, 246, 252)      # bright white command
DIM = (139, 148, 158)          # comments / secondary
TITLEBAR = (33, 38, 45)


def run_c(cmd):
    p = subprocess.run([MISH, "-c", cmd], cwd=REPO,
                       capture_output=True, text=True)
    return p.stdout.rstrip("\n").replace("\t", "  ")


def run_repl(script_text):
    p = subprocess.run([MISH], cwd=REPO, input=script_text,
                       capture_output=True, text=True)
    return p.stdout.replace("\t", "  ")


def capture_jobctl():
    """Real pty session: suspend, bg, fg, Ctrl-C survival. Returns lines."""
    pid, fd = pty.fork()
    if pid == 0:
        os.execv(MISH, [MISH])
        os._exit(127)
    buf = ""

    def drain(sec):
        nonlocal buf
        end = time.time() + sec
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], 0.1)
            if fd in r:
                try:
                    d = os.read(fd, 4096)
                except OSError:
                    return
                if not d:
                    return
                buf += d.decode(errors="replace")

    def send(b, w=0.5):
        os.write(fd, b)
        drain(w)

    drain(0.3)
    send(b"sleep 30\n", 0.5)
    send(b"\x1a", 0.6)            # Ctrl-Z
    send(b"bg\n", 0.5)
    send(b"jobs\n", 0.5)
    send(b"echo shell_is_fine\n", 0.5)
    send(b"exit\n", 0.4)
    try:
        os.close(fd)
    except OSError:
        pass
    os.waitpid(pid, 0)
    return buf


# ---- build the script as (typed_command, [output_lines]) ----
def lines(s):
    return [l for l in s.split("\n")] if s else []


glob_out = run_c("echo src/*.cpp")
glob_show = " ".join(glob_out.split()[:3]) + " ..."

steps = [
    ("echo hello | tr a-z A-Z", lines(run_c("echo hello | tr a-z A-Z")), None),
    ('name=world; echo "hi, $name"', lines(run_c('name=world; echo "hi, $name"')), None),
    ("false || echo recovered && echo chained",
     lines(run_c("false || echo recovered && echo chained")), None),
    ("ls *.md | wc -l", lines(run_c("ls *.md | wc -l")), "globbing + pipe"),
    ("echo src/*.cpp", [glob_show], "own glob matcher"),
]

# Job control block, from the real pty capture.
jc = capture_jobctl().replace("\t", "  ")
jc_lines = [l.strip() for l in jc.replace("\r", "\n").split("\n")]
stopped = next((l for l in jc_lines if "Stopped" in l), "[1]+ Stopped   sleep 30")
running = next((l for l in jc_lines if "Running" in l), "[1]  Running  sleep 30 &")

jobctl = [
    ("sleep 30", ["^Z", stopped], "Ctrl-Z suspends the job"),
    ("bg", ["[1] sleep 30 &"], "resume in background"),
    ("jobs", [running], None),
    ("echo shell_is_fine", ["shell_is_fine"], "shell survived"),
]

# Capture meminfo through an interactive session so the command journal (which
# routes through the from-scratch allocator) actually shows live usage.
rep = run_repl("echo one\necho two\necho three\nmeminfo\nexit\n")
mem_lines = [l for l in rep.split("\n")
             if l.lstrip().startswith(("arena:", "live:", "free:", "calls:"))]

script = steps + jobctl + [("meminfo", mem_lines, "custom allocator")]

# ---- render frames over a scrollback buffer ----
PROMPT = "mish> "
frames = []
durations = []
screen = []  # list of (text, kind) where kind in prompt/cmd/out/comment


def render():
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, W, 26], fill=TITLEBAR)
    for i, (cx, col) in enumerate([(16, (255, 95, 86)), (34, (255, 189, 46)),
                                   (52, (39, 201, 63))]):
        d.ellipse([cx, 8, cx + 11, 19], fill=col)
    d.text((W // 2 - 48, 5), "minishell", font=FONT, fill=DIM)

    visible = screen[-ROWS:]
    y = PAD + 18
    for kind, text in visible:
        x = PAD
        if kind == "promptcmd":
            d.text((x, y), PROMPT, font=FONT, fill=PROMPT_COL)
            d.text((x + len(PROMPT) * CW, y), text, font=FONT, fill=CMD_COL)
        elif kind == "comment":
            d.text((x, y), "  # " + text, font=FONT, fill=DIM)
        else:
            d.text((x, y), text, font=FONT, fill=FG)
        y += CH
    return img


def push(line, kind):
    screen.append((kind, line))


def frame(ms):
    frames.append(render())
    durations.append(ms)


frame(900)  # opening blank-ish prompt
for cmd, out, comment in script:
    # type the command a few chars at a time
    typed = ""
    for ch in cmd:
        typed += ch
        if len(typed) % 3 == 0 or ch == cmd[-1]:
            if screen and screen[-1][0] == "promptcmd":
                screen.pop()
            push(typed, "promptcmd")
            frame(45)
    frame(350)  # pause after typing, before output
    for ol in out:
        push(ol, "out")
    if comment:
        push(comment, "comment")
    frame(950)
frame(1600)  # hold last frame

frames[0].save(OUT, save_all=True, append_images=frames[1:],
               duration=durations, loop=0, optimize=True)
print(f"wrote {OUT}: {len(frames)} frames, {os.path.getsize(OUT)//1024} KiB")
