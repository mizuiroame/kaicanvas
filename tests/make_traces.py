"""Writes the made-up input of tests/traces: what a 240 Hz panel might give. Not recorded on
a console: none has been measured yet.

    python3 tests/make_traces.py tests/traces
"""
import math
import random
import sys
from pathlib import Path

STEP_US = 4166  # 240 samples per second.


class Trace:
    def __init__(self) -> None:
        self.us = 0
        self.lines = ["ktrace 1", "# made up by tests/make_traces.py"]

    def sample(self, *touches: tuple[int, float, float]) -> None:
        body = "".join(f" {i} {x:.2f} {y:.2f} 10.00" for i, x, y in touches)
        self.lines.append(f"touch {self.us} {len(touches)}{body}")
        self.us += STEP_US

    def lift(self) -> None:
        self.sample()
        self.us += 60 * STEP_US

    def save(self, path: Path) -> None:
        path.write_text("\n".join(self.lines) + "\n", encoding="ascii", newline="\n")


def handwriting(rng: random.Random) -> Trace:
    """Rows of loops, as cursive writing, and two long marks."""
    t = Trace()
    for row in range(3):
        for word in range(3):
            x0, y0 = 120 + word * 380, 150 + row * 170
            for i in range(140):
                a = i / 140 * 5 * 2 * math.pi
                x = x0 + i * 2 + 22 * math.cos(a) + rng.uniform(-0.4, 0.4)
                y = y0 + 34 * math.sin(a) + rng.uniform(-0.4, 0.4)
                t.sample((1, x, y))
            t.lift()
    for y in (620.0, 660.0):
        for i in range(60):
            t.sample((1, 100 + i * 18, y + 6 * math.sin(i / 9)))
        t.lift()
    return t


def pinch_and_palm() -> Trace:
    """A stroke, a pinch (no stroke), a stroke with a palm resting, a tap."""
    t = Trace()
    for i in range(80):
        t.sample((1, 200 + i * 8, 200))
    t.lift()
    for i in range(10):
        t.sample((1, 400, 400))
    for i in range(60):
        t.sample((1, 400 - i, 400), (2, 700 + i, 400))
    t.sample((2, 760, 400))
    t.lift()
    for i in range(20):
        t.sample((1, 300 + i * 6, 350))
    for i in range(60):
        t.sample((1, 420 + i * 6, 350), (7, 900 + i % 3, 640))
    t.lift()
    t.sample((1, 1000, 200))
    t.sample((1, 1000.5, 200))
    t.lift()
    return t


def main() -> None:
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    handwriting(random.Random(7)).save(folder / "handwriting.ktrace")
    pinch_and_palm().save(folder / "pinch-and-palm.ktrace")


if __name__ == "__main__":
    main()
