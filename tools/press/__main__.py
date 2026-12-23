"""The commands. Run from tools/: python3 -m press archive"""

import argparse
import contextlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CARD = ROOT / "card"
CACHE = ROOT / ".cache" / "press"


def arguments(args: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="press", description="Builds what goes on the reader's card.")
    commands = parser.add_subparsers(dest="command", required=True)

    def add(name: str, text: str) -> argparse.ArgumentParser:
        command = commands.add_parser(name, help=text, description=text)
        command.add_argument("--card", type=Path, default=CARD, help=f"the card folder, {CARD} if not given")
        return command

    add("fonts", "Build the fonts. Do this first.")
    for name, text in (("archive", "Build the whole magazine, newest issue first. Goes on where it stopped."),
                       ("sync", "Look for new articles and build only those.")):
        command = add(name, text)
        command.add_argument("--cache", type=Path, default=CACHE, help=f"saved pages, {CACHE} if not given")
    add("lesson", "Build a lesson from a Markdown file.").add_argument("file", type=Path)
    add("check", "Check everything in the card folder.")
    load = add("load", "Copy the card folder to the reader.")
    way = load.add_mutually_exclusive_group(required=True)
    way.add_argument("--usb", type=Path, metavar="PATH", help="where the reader's card is mounted")
    way.add_argument("--wifi", action="store_true", help="use the reader's file transfer screen")
    load.add_argument("--any-folder", action="store_true", help="for --usb: the folder need not look like a card")
    load.add_argument("--host", default="crosspoint.local", help="the reader's address, for --wifi")
    return parser.parse_args(args)


def run(options: argparse.Namespace) -> None:
    from . import files

    folders = [options.card, *([options.cache] if "cache" in options else [])]
    for folder in folders:
        if files.git_would_take(folder):
            sys.exit(f"{folder} is in a git repository that doesn't ignore it, so articles could be committed. "
                     "Pick a folder outside it, or one that .gitignore names.")
    if options.command in ("check", "load") and not options.card.is_dir():
        sys.exit(f"{options.card} is not a folder.")
    try:
        if options.command == "check":
            return work(options)
        with contextlib.ExitStack() as held:
            for folder in {folder.resolve() for folder in folders}:
                try:
                    held.enter_context(files.only_one(folder))
                except BlockingIOError:
                    sys.exit(f"Another press is working in {folder}. Wait until it is done.")
            work(options)
    except OSError as error:
        sys.exit(f"Stopped. {error}\nRun the command again when that is solved. What is built stays.")
    except KeyboardInterrupt:
        sys.exit("Stopped. Run the command again to go on from here.")


def work(options: argparse.Namespace) -> None:
    if options.command == "fonts":
        from . import fonts
        for path in fonts.build(options.card / ".fonts", Path.home() / ".cache" / "lamplight"):
            print(path)
        return

    from . import archive, check, fetch, lesson, load, magazine
    if options.command in ("archive", "sync", "lesson"):
        fonts = options.card / ".fonts"
        needed = ["LamplightDisplay-Regular", *(f"LamplightDay-{style}" for style in ("Regular", "Bold", "Italic", "BoldItalic"))]
        if not all((fonts / name.partition("-")[0] / f"{name}.ttf").exists() for name in needed):
            sys.exit(f"There are no fonts in {fonts}. Run python3 -m press fonts first.")
    if options.command in ("archive", "sync"):
        fetcher = fetch.Fetcher(options.cache, magazine.SITE)
        press = archive.Archive(options.card, fetcher, options.cache / "redraws")
        try:
            press.run(fresh=options.command == "sync")
        except fetch.Stop as stop:
            sys.exit(f"Stopped. {stop}\nRun the command again later. What is built stays.")
        print(f"{press.built} articles are built, {press.missing} are not. See {options.card / archive.REPORT}")
    elif options.command == "lesson":
        try:
            print(lesson.build(options.file, options.card))
        except (OSError, ValueError) as error:
            sys.exit(f"{options.file}: {error}")
    else:
        found = check.check(options.card)
        if found:
            sys.exit("\n".join([*found, f"{len(found)} problems."]))
        if options.command == "check":
            print("Everything is in order.")
            return
        try:
            if options.usb:
                load.usb(options.card, options.usb, any_folder=options.any_folder)
            else:
                load.wifi(options.card, options.host)
        except load.LoadError as error:
            sys.exit(str(error))


if __name__ == "__main__":
    run(arguments())
