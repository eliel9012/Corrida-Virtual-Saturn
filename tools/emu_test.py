#!/usr/bin/env python3
"""Play a scripted session in Mednafen and save one picture per second.

    tools/emu_test.py NAME "420:- 6:S 60:- 6:C 9000:@" SECONDS --firmware DIR

A script is a list of FIELDS:BUTTONS, counted in TV fields (60 a second). Buttons: S start, A B C X Y Z, l r (triggers),
U D L R, joined with +; - is nothing and @ is an autopilot that drives the race. The game is built in a copy, so the
sources and the release disc are never touched. DIR must hold your own Saturn BIOS, named as Mednafen expects.
"""
import argparse
import os
import re
import shutil
import signal
import subprocess
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUTTONS = dict(R="RIGHT", L="LEFT", D="DOWN", U="UP", S="START", A="A", C="C", B="B", X="X", Y="Y", Z="Z", r="R", l="L")

HEADER = """\
static const struct { uint32_t fields; uint16_t keys; } _script[] = { %s };

static uint16_t
script_drive(void)
{
        const car_t *p = &race.car[0];
        const int at = p->dist >> 16, bend = race_curve(at + 3), fast = p->speed >> 8;
        int32_t want = bend / 9 + %d;           /* the inside of the curve, away from the car ahead */
        uint16_t k = PERIPHERAL_DIGITAL_C;

        for (int i = 1; i < CARS; i++) {
                const int32_t gap = race.car[i].dist - p->dist, side = race.car[i].lane >> 8;

                if (gap > 0 && gap < 6 * 65536 && abs(side - want) < 70) {
                        want = side > 0 ? side - 80 : side + 80;
                }
        }
        const int32_t off = (p->lane >> 8) - want + p->steer / 12;

        k |= off > 6 ? PERIPHERAL_DIGITAL_LEFT : off < -6 ? PERIPHERAL_DIGITAL_RIGHT : 0;
        if (abs(bend) > 900 && fast > 78) {
                k |= PERIPHERAL_DIGITAL_A;
        } else if (abs(bend) < 250 && race.boost > 40 * 256) {
                k |= PERIPHERAL_DIGITAL_X;
        }
        return k;
}

static uint16_t
script_pad(uint32_t now, bool racing)
{
        const int count = sizeof(_script) / sizeof(_script[0]);
        uint32_t end = 0;

        for (int i = 0; i < count; i++) {
                end += _script[i].fields;
                if (now < end) {
                        return _script[i].keys != 0xFFFF ? _script[i].keys : racing ? script_drive() : 0;
                }
        }
        return 0;
}
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name")
    ap.add_argument("script")
    ap.add_argument("seconds", type=float)
    ap.add_argument("--firmware", type=Path, required=True)
    ap.add_argument("--out", type=Path, default=ROOT / "build/teste")
    ap.add_argument("--line", type=int, default=0, help="autopilot: lane offset, to drive badly on purpose")
    ap.add_argument("--define", default="", help="extra compiler flags")
    ap.add_argument("--region", default="jp")
    ap.add_argument("--home", type=Path, help="reuse a Mednafen folder, to keep the backup RAM")
    a = ap.parse_args()

    work = a.out / a.name
    if work.exists():
        work = a.out / f"{a.name}_{int(time.time())}"
    shutil.copytree(ROOT / "saturn", work / "saturn", ignore=shutil.ignore_patterns("build", "*.iso", "*.cue", "*.elf", "core"))
    rows = []
    for step in a.script.split():
        fields, keys = step.split(":")
        value = "0" if keys == "-" else "0xFFFF" if keys == "@" else "|".join("PERIPHERAL_DIGITAL_" + BUTTONS[k] for k in keys.split("+"))
        rows.append(f"{{ {fields}, {value} }}")
    (work / "saturn/script.h").write_text("#include <stdlib.h>\n\n" + HEADER % (", ".join(rows), a.line))

    for attempt in range(3):        # the compiler crashes now and then under x86 emulation
        p = subprocess.run(["docker", "run", "--rm", "--platform", "linux/amd64", "-v", f"{work.resolve()}:/work", "-w", "/work/saturn",
                            "ijacquez/yaul:latest", "make", f"EXTRA=-DSCRIPT {a.define}"], capture_output=True, text=True)
        if p.returncode == 0:
            break
    if p.returncode != 0:
        raise SystemExit((p.stdout + p.stderr)[-3000:])
    for line in p.stderr.splitlines():
        if "warning" in line:
            print(line)

    cue = next((work / "saturn").glob("*.cue"))
    cue.write_text(re.sub(r'FILE "[^"]*/', 'FILE "', cue.read_text()))
    home = a.home or work / "home"
    if not (home / "firmware").exists():
        (home / "firmware").mkdir(parents=True)
        for f in a.firmware.resolve().iterdir():
            os.symlink(f, home / "firmware" / f.name)
    with open(work / "log", "w") as log:
        m = subprocess.Popen(["mednafen", "-sound", "0", "-qtrecord", str(work / "run.mov"), "-video.fs", "0", "-ss.videoip", "0",
                              "-ss.shader", "none", "-ss.region_autodetect", "0", "-ss.region_default", a.region, str(cue.resolve())],
                             env=dict(os.environ, MEDNAFEN_HOME=str(home.resolve())), stdout=log, stderr=subprocess.STDOUT)
        time.sleep(a.seconds)
        m.send_signal(signal.SIGINT)
        m.wait()
    (work / "fr").mkdir()
    subprocess.run(["ffmpeg", "-v", "error", "-i", str(work / "run.mov"), "-vf", "fps=1,scale=330:240:flags=neighbor",
                    str(work / "fr/%03d.png")], check=True)
    print(work, len(list((work / "fr").iterdir())), "pictures")


if __name__ == "__main__":
    main()
