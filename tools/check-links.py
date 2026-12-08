#!/usr/bin/env python3
"""
Check the relative links in the repository's Markdown files, offline.

    python3 tools/check-links.py

For every tracked *.md file it takes each inline link `[text](target)` and
fails when

  - the target is a relative path that does not exist, or
  - the target carries a `#fragment` and the Markdown file it points at has
    no heading with that GitHub anchor.

Links to http(s) and mailto are not fetched: this runs without a network, so
it cannot rot with someone else's site. Text inside fenced code blocks and
inline code is skipped. Reference-style links are not used in this
repository and are not checked.

Stdlib only. Exit status 0 when every link resolves, 1 otherwise.
"""
import os
import re
import subprocess
import sys

LINK = re.compile(r"!?\[(?:[^\]\[]|\[[^\]]*\])*\]\(\s*<?([^)\s>]+)>?(?:\s+\"[^\"]*\")?\s*\)")
FENCE = re.compile(r"^\s*(```|~~~)")
INLINE_CODE = re.compile(r"`[^`\n]*`")
HEADING = re.compile(r"^\s{0,3}(#{1,6})\s+(.*?)\s*#*\s*$")
EXTERNAL = re.compile(r"^[a-zA-Z][a-zA-Z0-9+.-]*:")


def prose_lines(text):
    """Yield (line number, line) outside fenced code blocks."""
    fenced = False
    for n, line in enumerate(text.splitlines(), 1):
        if FENCE.match(line):
            fenced = not fenced
            continue
        if not fenced:
            yield n, line


def anchor(heading):
    """GitHub's anchor for a heading: lower case, punctuation dropped,
    spaces to hyphens. Markdown markup in the heading does not count."""
    h = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", heading)
    h = h.replace("`", "").replace("*", "").strip().lower()
    h = re.sub(r"[^\w\- ]", "", h)
    return h.replace(" ", "-")


_ANCHORS = {}


def anchors(path, cache=_ANCHORS):
    """The set of heading anchors in a Markdown file, read once per file."""
    if path not in cache:
        seen, out = {}, set()
        with open(path, encoding="utf-8") as f:
            for _, line in prose_lines(f.read()):
                m = HEADING.match(line)
                if not m:
                    continue
                a = anchor(m.group(2))
                k = seen.get(a, 0)
                seen[a] = k + 1
                out.add(a if k == 0 else f"{a}-{k}")
        cache[path] = out
    return cache[path]


def check(root, files):
    errors = []
    for md in files:
        with open(os.path.join(root, md), encoding="utf-8") as f:
            text = f.read()
        for n, line in prose_lines(text):
            for m in LINK.finditer(INLINE_CODE.sub("", line)):
                target = m.group(1)
                if EXTERNAL.match(target):
                    continue
                path, _, frag = target.partition("#")
                if path.startswith("/"):
                    dest = os.path.join(root, path.lstrip("/"))
                elif path:
                    dest = os.path.join(root, os.path.dirname(md), path)
                else:
                    dest = os.path.join(root, md)
                dest = os.path.normpath(dest)
                if not os.path.exists(dest):
                    errors.append(f"{md}:{n}: {target}: no such file")
                elif frag and dest.endswith(".md") and frag.lower() not in anchors(dest):
                    errors.append(f"{md}:{n}: {target}: no heading with that anchor")
    return errors


def main():
    root = subprocess.check_output(
        ["git", "rev-parse", "--show-toplevel"], text=True).strip()
    files = subprocess.check_output(
        ["git", "ls-files", "-z", "*.md"], cwd=root, text=True).split("\0")
    files = [f for f in files if f and os.path.exists(os.path.join(root, f))]
    errors = check(root, files)
    for e in errors:
        print(e)
    if errors:
        print(f"link check FAILED: {len(errors)} broken link(s) in {len(files)} files")
        return 1
    print(f"link check OK: {len(files)} Markdown files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
