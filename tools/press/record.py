"""What press left out of an article or was unsure about, as lines for press-report.json."""

from collections import Counter

from .words import count

START = 12  # Words of a part that was left out, so it can be found again on the page.


class Record:
    def __init__(self):
        self.lines: Counter = Counter()
        self.notes: list[str] = []

    @property
    def left_out(self) -> list[str]:
        return [line if times == 1 else f"{line}, {times} times" for line, times in self.lines.items()]

    def drop(self, what: str, text: str = "", others: int = 0) -> None:
        """A part that is not in the EPUB: its words, and how many pictures, players or tables went with it."""
        if not text and not others:
            return
        start = " ".join(text.split()[:START]) + (" …" if len(text.split()) > START else "")
        size = [f"{count(text)} words"] if text else []
        if others:
            size.append(f"{others} pictures, players or tables" if others > 1 else "1 picture, player or table")
        self.lines[f"{what}: {start} ({', '.join(size)})" if text else f"{what} ({size[0]})"] += 1

    def note(self, line: str) -> None:
        if line not in self.notes:
            self.notes.append(line)
