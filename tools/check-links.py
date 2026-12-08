#!/usr/bin/env python3
"""
Check the relative links in the repository's Markdown files, offline.

    python3 tools/check-links.py

For every tracked *.md file it takes each inline link `[text](target)` and
fails when

  - the target is a relative path that is not a tracked file or a directory
    of tracked files (compared case-sensitively, whatever the filesystem
    does), or
  - the target carries a `#fragment` and the Markdown file it points at has
    no heading with that GitHub anchor.

Links to http(s) and mailto are not fetched: this runs without a network, so
it cannot rot with someone else's site.

Not checked: text inside fenced code blocks, code spans and HTML comments;
`#L12` line fragments; reference-style links and HTML `<a>` tags, which this
repository does not use. Known limit: a link inside a code block that is
indented instead of fenced is checked like prose.

Stdlib only. Exit status 0 when every link resolves, 1 otherwise.
"""
import html
import os
import re
import subprocess
import sys
from urllib.parse import unquote

# [text](target "title"): text may nest brackets two deep; the target is
# <in angle brackets> or runs to the first space or closing parenthesis, and
# may itself hold one level of balanced parentheses.
LINK = re.compile(
    r"(?<!\\)!?\[(?:[^\]\[]|\[(?:[^\]\[]|\[[^\]\[]*\])*\])*\]"
    r"\(\s*(?:<([^>\n]+)>|((?:[^()\s]|\([^()\s]*\))+))"
    r"(?:\s+(?:\"[^\"]*\"|'[^']*'|\([^)]*\)))?\s*\)")
FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})(.*)$")
CODE_SPAN = re.compile(r"(?<!`)(`+)(?!`)(.+?)(?<!`)\1(?!`)", re.S)
COMMENT = re.compile(r"<!--.*?-->", re.S)
ATX = re.compile(r"^ {0,3}(#{1,6})[ \t]+(.*?)(?:[ \t]+#+)?[ \t]*$")
SETEXT = re.compile(r"^ {0,3}(=+|-+)[ \t]*$")
EXTERNAL = re.compile(r"^[a-zA-Z][a-zA-Z0-9+.-]*:")
LINE_FRAGMENT = re.compile(r"^L\d+(-L\d+)?$")


def blank(match):
    """The matched text with everything but its line breaks removed, so
    offsets after it still fall on the right line."""
    return re.sub(r"[^\n]", " ", match.group(0))


def without_fences(text):
    """The text with fenced code blocks blanked, line for line. A block
    closes only on a fence of the same character, at least as long as the
    one that opened it, with nothing after it."""
    out, opener = [], None
    for line in text.split("\n"):
        m = FENCE.match(line)
        if opener is None:
            if m and not (m.group(1)[0] == "`" and "`" in m.group(2)):
                opener = m.group(1)
                out.append("")
            else:
                out.append(line)
        else:
            if (m and m.group(1)[0] == opener[0]
                    and len(m.group(1)) >= len(opener)
                    and not m.group(2).strip()):
                opener = None
            out.append("")
    return "\n".join(out)


def prose(text):
    """The text with fenced blocks, HTML comments and code spans blanked."""
    text = COMMENT.sub(blank, without_fences(text))
    return CODE_SPAN.sub(blank, text)


def anchor(heading):
    """GitHub's anchor for a heading: markup dropped, lower case,
    punctuation removed, each space a hyphen."""
    h = re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", heading)
    parts = re.split(r"(`+[^`]*`+)", h)
    for i, part in enumerate(parts):
        if part.startswith("`"):
            parts[i] = part.strip("`")
        else:
            part = html.unescape(re.sub(r"<[^>]+>", "", part))
            part = part.replace("*", "")
            # emphasis underscores, not the ones inside a word
            parts[i] = re.sub(r"(?<!\w)_+|_+(?!\w)", "", part)
    h = "".join(parts).strip().lower()
    h = re.sub(r"[^\w\- ]", "", h)
    return h.replace(" ", "-")


def headings(text):
    lines = without_fences(COMMENT.sub(blank, text)).split("\n")
    for i, line in enumerate(lines):
        m = ATX.match(line)
        if m:
            yield m.group(2)
        elif (SETEXT.match(line) and i and lines[i - 1].strip()
              and not ATX.match(lines[i - 1])
              and (i < 2 or lines[i - 2].strip() == "")):
            yield lines[i - 1].strip()


_ANCHORS = {}


def anchors(path):
    """The set of heading anchors in a Markdown file, read once per file."""
    if path not in _ANCHORS:
        seen, out = {}, set()
        with open(path, encoding="utf-8") as f:
            for h in headings(f.read()):
                a = anchor(h)
                k = seen.get(a, 0)
                seen[a] = k + 1
                out.add(a if k == 0 else f"{a}-{k}")
        _ANCHORS[path] = out
    return _ANCHORS[path]


def check(root, files):
    """Return one message per broken link. `files` are the tracked paths,
    relative to `root`; the Markdown ones among them are read."""
    tracked = set(files)
    dirs = {""}
    for f in files:
        while "/" in f:
            f = f.rsplit("/", 1)[0]
            dirs.add(f)
    errors = []
    for md in sorted(f for f in files if f.endswith(".md")):
        with open(os.path.join(root, md), encoding="utf-8") as f:
            text = prose(f.read())
        for m in LINK.finditer(text):
            target = m.group(1) or m.group(2)
            if EXTERNAL.match(target):
                continue
            n = text.count("\n", 0, m.start()) + 1
            path, _, frag = target.partition("#")
            path = unquote(path.partition("?")[0])
            frag = unquote(frag)
            if path.startswith("/"):
                dest = os.path.normpath(path.lstrip("/"))
            elif path:
                dest = os.path.normpath(os.path.join(os.path.dirname(md), path))
            else:
                dest = md
            dest = "" if dest == "." else dest
            if dest.startswith(".."):
                errors.append(f"{md}:{n}: {target}: points outside the repository")
            elif dest not in tracked and dest not in dirs:
                errors.append(f"{md}:{n}: {target}: no such tracked file")
            elif (frag and dest.endswith(".md") and not LINE_FRAGMENT.match(frag)
                  and frag not in anchors(os.path.join(root, dest))):
                errors.append(f"{md}:{n}: {target}: no heading with that anchor")
    return errors


def main():
    root = subprocess.check_output(
        ["git", "rev-parse", "--show-toplevel"], text=True).strip()
    files = subprocess.check_output(
        ["git", "ls-files", "-z"], cwd=root, text=True).split("\0")
    files = [f for f in files if f and os.path.exists(os.path.join(root, f))]
    errors = check(root, files)
    count = sum(f.endswith(".md") for f in files)
    for e in errors:
        print(e)
    if errors:
        print(f"link check FAILED: {len(errors)} broken link(s) in {count} Markdown files")
        return 1
    print(f"link check OK: {count} Markdown files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
