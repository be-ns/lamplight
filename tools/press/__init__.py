"""press: turns a magazine archive and Markdown lessons into EPUBs and catalogs for Lamplight."""

import sys

# Pages are walked by functions that call themselves for every level. lxml reads up to 2048 levels.
sys.setrecursionlimit(max(20_000, sys.getrecursionlimit()))
