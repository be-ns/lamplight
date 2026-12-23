"""T8: random touches, swipes and keys. No crash, no frozen screen, and Home still opens.

Best with a simulator that was built with -DLAMPSIM_SANITIZE=ON. As a test it is a short run. The whole suite is

    python3 test/lampsim/test_t08_random.py --actions 5000 --seed 1     (and --seed 2, --seed 3)

It goes on where the last run stopped with --continue, so --chunk 250 --chunks 4 fits into a minute.
"""

import argparse
import json
import os
import pathlib
import random
import shutil
import subprocess
import sys
import tempfile

import invented
from lampsim import CLOCK, EVENING, Magazine, ReaderCase, Result, book, prose, write_settings

PLACES = (  # what a hand reaches for more often than a place by chance
    (240, 150), (440, 20), (240, 482), (240, 566), (240, 650), (90, 740), (240, 740), (390, 740), (240, 130),
    (240, 400), (60, 400), (430, 400), (100, 760), (240, 760), (380, 760), (60, 40), (240, 190), (450, 270),
)  # fmt: skip


def actions(seed, first, count):
    """The lines of a script for these actions. The same seed gives the same ones, however they are cut into runs."""
    for number in range(first, first + count):
        dice = random.Random(f"{seed}/{number}")
        x, y = dice.choice(PLACES) if dice.random() < 0.55 else (dice.randrange(480), dice.randrange(800))
        roll = dice.random()
        if roll < 0.5:
            yield f"tap {x} {y}"
        elif roll < 0.58:
            yield f"hold {x} {y} {dice.randint(400, 1500)}"
        elif roll < 0.74:
            to = dice.randrange(480), dice.randrange(800)
            yield f"drag {x} {y} {to[0]} {to[1]} {dice.randint(60, 700)}"
        elif roll < 0.79:
            side = dice.choice(("240 2 240 400", "400 400 60 400", "60 400 400 400", "5 600 5 200", "475 200 475 600"))
            yield f"drag {side} {dice.randint(80, 400)}"
        elif roll < 0.82:
            yield f"drag2 {x} {y} {dice.randrange(480)} {dice.randrange(800)} 700 400"
        elif roll < 0.9:
            yield "home"
        elif roll < 0.92:
            yield "home_hold"
        elif roll < 0.97:
            yield f"key {dice.choice(('up', 'down'))} {dice.choice((80, 100, 900))}"
        elif roll < 0.985:
            yield "key power 80"
        elif roll < 0.99:
            yield "sleep"
            yield "wake"
            yield "wait 1500"
        else:
            yield "wait 20000"
        yield dice.choice(("idle", "idle", "wait 60", "wait 300", "wait 900"))


def card_for(folder):
    """A card with something of everything."""
    write_settings(folder)
    Magazine(folder, issues=4, pieces=4)
    book(folder / "Books/The long road.epub", "The long road", [prose(9)] * 3)
    invented.write(folder / "Books/A hard one.epub", chapters=2, seed=8)
    book(folder / "Lessons/Why lamps smoke.epub", "Why lamps smoke", ["<h1>Why lamps smoke</h1>" + prose(3), prose(6)])


class Run:
    """One seed on one simulated reader, in parts."""

    def __init__(self, card, out, seed):
        self.card, self.out, self.seed = card, out, seed

    def part(self, first, count, check_home=True):
        """Gives back what went wrong, or nothing."""
        lines = []
        for i, line in enumerate(actions(self.seed, first, count)):
            lines.append(line)
        # From any screen: the key goes back, held it goes Home, and a tap ends what waits for one.
        ways_home = ["idle", "wait 1000"] + ["home_hold", "idle", "wait 800"] * 3
        end = [*ways_home, "shot home", "text home", "sleep"] if check_home else ["sleep"]
        script = self.out.parent / f"{self.out.name}.lamp"
        script.write_text("\n".join([*(["wake"] if first else []), "idle", *lines, *end]) + "\n")
        command = [os.environ["LAMPSIM"], "--card", self.card, "--script", script, "--out", self.out]
        command += ["--first-boot-time", str(EVENING if self.seed % 2 else CLOCK), *(["--continue"] if first else [])]
        done = subprocess.run(command, capture_output=True, text=True)
        said = done.stdout + done.stderr
        if done.returncode or "runtime error" in said or "AddressSanitizer" in said:
            return f"exit code {done.returncode}: {said[-4000:]}"
        run = Result(self.out)
        bad = [e for e in run.events if e["type"] in ("error", "firmware_deadlock", "deadlock")]
        panics = [e for e in run.events if e["type"] == "boot" and e["reason"] == "panic"]
        if bad or panics:
            return f"events: {json.dumps((bad + panics)[:5])}"
        # In any language: the names of the sources stand at the foot of Home.
        if check_home and len({word["x"] for word in run.text("home") if word["baseline"] == 735}) < 3:
            return f"Home doesn't open, but this: {run.said('home')[:200]!r}"
        return ""


class Random(ReaderCase):
    def test_two_hundred_actions(self):
        card_for(self.card)
        run = Run(self.card, self.out, seed=11)
        for first in (0, 100):
            self.assertEqual(run.part(first, 100), "")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--actions", type=int, default=5000, help="stop there")
    parser.add_argument("--chunk", type=int, default=250, help="actions in one run of the simulator")
    parser.add_argument("--chunks", type=int, default=0, help="stop after so many, to go on later with --continue")
    parser.add_argument("--continue", dest="go_on", action="store_true")
    parser.add_argument("--folder", type=pathlib.Path, help="keeps the card, the last output and the state here")
    options = parser.parse_args()
    folder = options.folder or pathlib.Path(tempfile.mkdtemp(prefix="random"))
    state = folder / "done.txt"
    if not options.go_on:
        shutil.rmtree(folder, ignore_errors=True)
        (folder / "card").mkdir(parents=True)
        shutil.copytree(pathlib.Path(os.environ["LAMPFONTS"]) / ".fonts", folder / "card/.fonts")
        card_for(folder / "card")
        state.write_text("0")
    run = Run(folder / "card", folder / "out", options.seed)
    first, chunks = int(state.read_text()), 0
    while first < options.actions and not (options.chunks and chunks == options.chunks):
        count = min(options.chunk, options.actions - first)
        problem = run.part(first, count)
        if problem:
            print(f"seed {options.seed}, actions {first} to {first + count}, in {folder}: {problem}")
            sys.exit(1)
        first, chunks = first + count, chunks + 1
        state.write_text(str(first))
    print(f"seed {options.seed}: {first} of {options.actions} actions, no problem")


if __name__ == "__main__":
    main()
