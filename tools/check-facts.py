#!/usr/bin/env python3
"""Cross-file fact agreement check.

Some numbers in this repository are stated in more than one place: in a
reference document, in CLAUDE.md, and in the source that implements them.
This script fails when two copies disagree, or when the text beside a copy
stops saying what its marker claims.

HOW A TAG WORKS. Put a marker beside each site that states the fact:

    the node is disturbed by **134 mV (2.9 %)**
    <!-- fact:j4-node-disturbance 134 mV|2.9 % -->

In C/C++/Go, `// fact:<id> <value>` instead of the HTML comment; `--` and
`#` leaders work too, for SQL and python.

Needles are separated by `|`. When a needle must itself contain a `|`, which
it must to assert a markdown table ROW rather than three words that happen
to be nearby, separate them with `;;` instead:

    <!-- fact:example-table-row ground | yellow;;black | 0.3 V parked -->

The id in that example is deliberately not a real one. Using `;;` anywhere
in the value switches the whole value to `;;`.

Two things are checked:

  1. AGREEMENT: every site tagged with the same id carries the same value.
  2. ANCHORING: every needle in the value appears in the text within
     CONTEXT_LINES of its own marker. Without this, a tag proves only that
     the tags agree with each other. With it, editing the text and
     forgetting the tag fails the build.

Comparison is normalised, not literal: case, markdown emphasis, Ω vs K,
µ vs u, and the space in "16.4 kΩ" / "16.4 K" / "16.4K" are all the same
string here. Two sites may render a number differently; they may not
disagree about it.

SEVERAL MARKERS ON ONE LINE are supported (a markdown table row cannot take
a marker on its own line). An HTML marker ends at `-->`, so two of them
coexist; a `//`, `--` or `#` marker has no terminator and its value runs to
the END of the line, so a second marker after one of those is swallowed into
its value. A marker's own text is never evidence: every marker is stripped
from the context window before needles are searched for.

`fact:<id>@<n>` TIGHTENS THE WINDOW for that one marker: the needles must
appear within n lines of it instead of CONTEXT_LINES. The window is
symmetric: n lines either side. Use `@1` on the sentence next to the marker
when the paragraph around it repeats the value, because with the default
window those repetitions satisfy the needle and the sentence itself can be
edited freely. The cost: a comment or paragraph above a tight marker is
inside the window too (see brew_guard.h, where the comment had to stop
quoting the numbers), and rewrapping a line can move the value out of the
window. Do not contort prose to satisfy this script.

`@n` is part of the id token, not the value, so it does not take part in the
agreement check: two sites of one fact may carry different windows.

LIMITS, so that nobody trusts this further than it goes:

  - A tag pins presence, not meaning. A site that keeps the needle's literal
    while promoting a different value ("330 ohm, 1 % is the other option")
    still passes.
  - It pins literals, not relationships: `BREW_GUARD_MS = 75000` and "75 s"
    are two facts, and nothing here ties them.
  - An untagged site is invisible. The registry below pins a minimum number
    of files per fact (and for some a minimum number of sites), so deleting
    a tagged file's last marker fails, but adding an untagged copy passes.
    Tag new sites as you write them.
  - A needle satisfied by two or more lines in its window is a weak anchor:
    the check cannot tell which line was edited. These are listed at the
    end of a run as a warning. A quiet report is not a guarantee either;
    only a planted edit proves an anchor.
"""

import os
import re
import subprocess
import sys
from collections import defaultdict

# Lines either side of a marker that count as "its prose".
CONTEXT_LINES = 10

# Facts that must stay tagged, and the minimum number of distinct FILES each
# must appear in. A fact below its minimum fails the build: a site was
# deleted or lost its marker. Raise a number when you tag a new file; never
# lower one to make the build pass without saying why in the commit message.
#
# It counts files, not markers: the point of a minimum is coverage across
# files, and two markers in one file prove nothing about any other file. The
# cost is that deleting a second marker inside an already-counted file does
# not fail here. `min_sites` is optional and counts markers, for the facts
# whose sites share a file.
#
# `claude_md` means one of those files must be CLAUDE.md: these are the
# numbers the auto-loaded file repeats from the reference docs.
REQUIRED = {
    # Invariant 1 cites this as the one disturbance figure checked by a meter.
    "j4-node-disturbance": {"min_files": 2, "claude_md": True},
    # The three fitted dividers. The corner tables are in
    # docs/reference/taps-and-dividers.md.
    "divider-j2":          {"min_files": 2, "claude_md": True},
    "divider-j4":          {"min_files": 2, "claude_md": True},
    # J5's shunt: a stale 15 K reads as a live instruction. main.cpp states it
    # too, where the pin comments size the levels.
    "divider-j5-shunt":    {"min_files": 3, "claude_md": True},
    # Datasheet constant. Invariant 3 forbids baking it into stored data, so
    # the documented value is the only copy there is.
    "digmesa-k-factor":    {"min_files": 3, "claude_md": True},
    # Firmware constant with a known-insufficient value. The header is the
    # source of truth.
    "brew-guard-ms":       {"min_files": 4, "claude_md": True},
    # The constant itself, as opposed to the seconds the prose quotes. One
    # file on purpose: `brew-guard-ms` on the same line did not guard it,
    # because the comment above satisfied the seconds needle.
    "brew-guard-ms-const": {"min_files": 1, "claude_md": False},
    # Which colour is which conductor on the J4 lead. `+` is the conductor
    # with the read-only rule, so a wrong row puts a probe on it.
    "j4-conductor-map":    {"min_files": 1, "claude_md": False},
    # The one rule that is deliberately stated twice (CLAUDE.md and
    # docs/build/safety.md). The tag stops the two copies drifting apart.
    "j4-plus-readonly":    {"min_files": 2, "claude_md": True},
    # The arm-window cap of the proposed gate: it keeps a hold under the
    # ~2 s reprogram threshold. If the gate is dropped, move the tags to
    # whatever then bounds the arm window; do not just delete the entry.
    "arm-window-cap":      {"min_files": 2, "claude_md": True},
    # The one-shot pulse target, and the drive RC with its measured width.
    "oneshot-target":      {"min_files": 2, "claude_md": True},
    "oneshot-rc":          {"min_files": 2, "claude_md": True},
    # The proposed gate's measured RC candidate.
    "gate-rc-candidate":   {"min_files": 2, "claude_md": True},
    # The display bus protocol and driver.
    "display-bus-driver":  {"min_files": 2, "claude_md": True},
    # The relay LED resistor, and the 3.0 mA operate guarantee, which is a
    # 25 C figure: the value pins the number and its temperature together.
    # One home each, docs/reference/drive.md.
    "led-drive-resistor":       {"min_files": 1, "claude_md": False},
    "photomos-guarantee-25c":   {"min_files": 1, "claude_md": False},
    # stop_ms: which ending backdates, and by how much a lift while settling
    # could move it. Stated in the reference doc, the detector header and the
    # migrations that define the column and the views. min_sites is set
    # because several sites share a file, which min_files cannot see.
    "stop-ms-backdating":  {"min_files": 3, "min_sites": 3, "claude_md": False},
    "stop-ms-lift-bound":  {"min_files": 4, "min_sites": 5, "claude_md": False},
    # The table rows that say WHICH ending backdates. A plain needle pins
    # presence, not mapping, so this uses the `;;` row form.
    "stop-ms-row-mapping": {"min_files": 1, "claude_md": False},
    # The constants the prose quotes as "2 s" and "5 s". These pin literals,
    # not relationships: editing a constant and its own marker together is
    # green while prose elsewhere still says 2 s. What they catch is the
    # half-edit.
    "stop-window-ms-const": {"min_files": 1, "claude_md": False},
    "settle-ms-const":      {"min_files": 1, "claude_md": False},
}

SCAN_SUFFIXES = (".md", ".h", ".cpp", ".c", ".go", ".sql", ".py")

# This file is full of example markers; scanning it would invent facts.
SKIP_PATHS = {"tools/check-facts.py"}

# `<!--` for markdown/HTML, `//` for C/C++/Go, `--` for SQL, `#` for python
# and shell. SCAN_SUFFIXES covers .sql and .py, and an earlier version of this
# regex accepted neither of their comment leaders -- so a tag written there
# was silently ignored, and the registry could not notice a site that never
# registered in the first place. Found by review, 2026-10-19.
MARKER = re.compile(
    # `(@\S*)?` is deliberately loose. With `(@\d+)?` a typo like `@1x`, `@ `
    # or a bare `@` made the whole pattern fail to match, so the marker was
    # SILENTLY DROPPED -- not reported, just gone -- and its text was not
    # stripped from a neighbour's context either, so its value could vacuously
    # anchor a sibling marker. Planted `@1x` plus `FIT 16.4K -> FIT 15K` and
    # the run was green with the superseded shunt back in the firmware and
    # min_files still satisfied. Matching loosely and validating below turns
    # a typo into an error. Found by review, 2026-10-20.
    r"(?:<!--|//|--|#)\s*fact:([a-z0-9][a-z0-9-]*)(@\S*)?\s+(.+?)\s*(?:-->|$)"
)


def needle_in(needle, context):
    """Substring match, but a needle that starts like a number or a word
    must not match in the MIDDLE of one: "330 ohm, 1 %" is not present in
    "1330 ohm, 1 %", and "2.9 %" is not present in "12.9 %". Without this the
    check pinned a character sequence, not a value. Found by review of
    00439f6.

    The start boundary rejects a preceding word character (any script),
    digit, `.`, `,` or `-`: so `-134 mV` (normalise() turns a minus sign into
    `-`) does not satisfy "134 mV", nor `1,330` satisfy "330". The end
    boundary rejects a following digit, or a following `.`, `,` or `-` and
    digit, so "330 ohm, 1 %" does not match "330 ohm, 1 %5", and "pin 1"
    matches none of "pin 10", "pin 1.5", "pin 1,5", "pin 1-5" (but does match
    "pin 1." or "pin 1, and" -- punctuation, no digit after). A consequence
    worth knowing: an UNSPACED list or range after a needle ("150k,220k",
    "0.4-0.65" when the needle is "0.4") is rejected too. No live site is
    affected. It deliberately does
    NOT reject a following letter: normalise() strips markdown emphasis and
    backticks, which GLUES words together ("pin 1 `VSS`" becomes "pin 1vss"),
    and a letter-rejecting end boundary failed a live site on exactly that.
    So "75s" still matches inside "75 seconds" -- after normalise() collapses
    the space, "75 seconds" is "75seconds" -- an open hole, stated here.
    Some live needles end in a digit after normalise() (the J4 conductor row
    and the 3 W IRM-03-5 rule), which is why the end boundary exists; the
    history of how it was found is in the commit log, not here, because a
    docstring cannot be checked against its own count.
    Review of 271a1f9 found the start-only version let the signed, comma and
    trailing-digit cases through. Known false failure, deliberately kept: a needle
    glued to a period with no space ("stock.330") is rejected, because the
    alternative is allowing "0.330" to match "330".

    A needle that STARTS with a non-alphanumeric ("+5 V", "(x)") skips the
    boundary entirely and is a plain substring. None exists today."""
    if needle[0].isalnum():
        return re.search(
            r"(?<![\w.,\-])" + re.escape(needle) + r"(?![0-9]|[.,\-][0-9])", context
        ) is not None
    return needle in context


def split_needles(value):
    """`;;` wins when present, so a needle can contain a literal `|`.

    Without this, a tag on a markdown table could only assert that a set of
    words appears nearby -- which does not pin a MAPPING. Reproduced by
    review on 2026-10-19: swapping the `yellow` and `green` cells between
    the `T` and `+` rows of the J4 conductor table still passed, on the one
    connector where a swapped colour puts a probe on the read-only wire.
    """
    sep = ";;" if ";;" in value else "|"
    return [n for n in value.split(sep) if n.strip()]


def normalise(text):
    """Collapse the renderings this repo legitimately varies between.

    "16.4 kΩ", "16.4 K" and "16.4K" are the same number written three ways,
    and all three are in the repo today. "2.7 %" and "2.9 %" are not.
    """
    t = text.lower()
    for ch in (" ", " ", " "):
        t = t.replace(ch, " ")
    t = re.sub(r"[*`~]", "", t)
    # Blockquote markers are layout, not content. Without this, a rule
    # wrapped as "> ... and nothing\n> else." cannot be matched by any
    # needle that spans the line break -- and the J4 `+` rule, the one
    # clause in this repo that is deliberately stated twice, is a
    # blockquote in both copies with DIFFERENT wrap points.
    t = re.sub(r"(?m)^[ \t]*>+[ \t]?", "", t)
    for ch in ("−", "–", "—"):
        t = t.replace(ch, "-")
    t = t.replace("kω", "k").replace("ω", "ohm")
    t = t.replace("µ", "u").replace("μ", "u")
    t = re.sub(r"\bkohm\b", "k", t)
    # "134 mV" -> "134mv", "5 %" -> "5%": digit followed by a unit word.
    t = re.sub(r"(\d)\s+(?=[a-z%])", r"\1", t)
    t = re.sub(r"\s*/\s*", "/", t)
    t = re.sub(r"\s*\+\s*", "+", t)
    t = re.sub(r"\s+", " ", t)
    return t.strip()


def repo_root():
    """Everything below is relative to the repo root.

    SKIP_PATHS and the `claude_md` registry rule are root-relative paths, so
    running this from tools/ used to produce a page of false errors AND scan
    this file's own docstring, inventing facts from its examples. Found by
    review, 2026-10-19.
    """
    return subprocess.run(
        ["git", "rev-parse", "--show-toplevel"],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()


def tracked_files():
    # --others --exclude-standard includes files that are new and not yet
    # `git add`ed. Without it a brand-new doc is invisible to this check
    # until the commit that adds it -- which is precisely the commit where
    # its markers are most likely to be wrong, and it cost a false pass.
    out = subprocess.run(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"],
        capture_output=True,
        text=True,
        check=True,
        cwd=repo_root(),
    ).stdout
    for path in out.split("\0"):
        if not path or path in SKIP_PATHS:
            continue
        if path.endswith(SCAN_SUFFIXES):
            yield path


def collect():
    root = repo_root()
    sites = defaultdict(list)
    errors_at_parse = []
    for path in tracked_files():
        try:
            lines = open(os.path.join(root, path), encoding="utf-8").read().splitlines()
        except UnicodeDecodeError:
            continue
        except (FileNotFoundError, IsADirectoryError):
            # `git ls-files --cached` lists a file that has been deleted or
            # moved in the worktree but not yet staged. That is an ordinary
            # mid-edit state, not a reason to traceback. Found by review.
            continue
        for i, line in enumerate(lines):
            # finditer, not search: a markdown table row cannot take a
            # marker on its own line, so two facts tagged inline on one row
            # are legitimate -- and `search` silently registered only the
            # first, which let a site lose its tag without the build noticing.
            # Found 2026-10-19 while tagging the photoMOS drive figures.
            for m in MARKER.finditer(line):
                # `@n` on the id tightens this marker's window. See the
                # docstring: the default of 10 lines is satisfied by the
                # paragraph's own restatements of the value, so a headline
                # site needs @1 to actually guard its headline.
                suffix = m.group(2)
                # isdecimal(), not isdigit(): isdigit() accepts '²' and the
                # int() below then raises ValueError instead of this error.
                if suffix and not suffix[1:].isdecimal():
                    errors_at_parse.append(
                        f"{path}:{i + 1} fact:{m.group(1)} has a malformed window "
                        f"suffix {suffix!r}. It must be `@` followed by digits, "
                        f"e.g. `@1`. A malformed suffix used to drop the marker "
                        f"silently."
                    )
                    suffix = None
                span = int(suffix[1:]) if suffix else CONTEXT_LINES
                if suffix and span == 0:
                    # @0 leaves only the marker's own line, which is stripped
                    # of its marker -- so every needle fails and the message
                    # blames the prose. Same reasoning as the upper bound:
                    # reject the typo rather than act on it.
                    errors_at_parse.append(
                        f"{path}:{i + 1} fact:{m.group(1)} has @0, which leaves no "
                        f"lines to search. The smallest useful window is @1, the "
                        f"marker's own line and its neighbours."
                    )
                    span = CONTEXT_LINES
                elif span > CONTEXT_LINES:
                    # `@n` exists to TIGHTEN. Widening silently would make a
                    # weak anchor look deliberate, so it is an error rather
                    # than a clamp -- a clamp would hide the typo.
                    errors_at_parse.append(
                        f"{path}:{i + 1} fact:{m.group(1)} has @{span}, above the "
                        f"CONTEXT_LINES default of {CONTEXT_LINES}. `@n` tightens "
                        f"the window; it is not a way to widen one."
                    )
                    span = CONTEXT_LINES
                lo = max(0, i - span)
                hi = min(len(lines), i + span + 1)
                # No marker's text is evidence for anything. Stripping only
                # line i left an ADJACENT marker line's value in the window,
                # so two facts with overlapping needles on neighbouring lines
                # could anchor each other vacuously. Found by review of
                # d5f36d8; no live fact was affected.
                context = "\n".join(
                    MARKER.sub("", lines[j]) for j in range(lo, hi)
                )
                sites[m.group(1)].append(
                    {
                        "path": path,
                        "line": i + 1,
                        "span": span,
                        "lines": lines,
                        "value": m.group(3),
                        "context": normalise(context),
                    }
                )
    return sites, errors_at_parse


def main():
    sites, errors = collect()

    for fact, entries in sorted(sites.items()):
        # 1. agreement
        by_value = defaultdict(list)
        for e in entries:
            by_value[normalise(e["value"])].append(e)
        if len(by_value) > 1:
            lines = [f"fact:{fact} -- {len(by_value)} different values:"]
            for value, group in sorted(by_value.items()):
                where = ", ".join(f"{e['path']}:{e['line']}" for e in group)
                lines.append(f"    {value!r}  <-  {where}")
            errors.append("\n".join(lines))

        # 2. anchoring
        for e in entries:
            for needle in split_needles(e["value"]):
                n = normalise(needle)
                if n and not needle_in(n, e["context"]):
                    errors.append(
                        f"fact:{fact} at {e['path']}:{e['line']} claims {needle.strip()!r} "
                        f"but no such text appears within {e['span']} lines of the "
                        f"marker. Either the prose changed and the tag did not, the "
                        f"tag is on the wrong line, or — at a tight @n — the line was "
                        f"rewrapped without changing the value, which is a cost of "
                        f"@n and is fixed by rewrapping back or widening it."
                    )

    # 3. registry
    for fact, rule in sorted(REQUIRED.items()):
        entries = sites.get(fact, [])
        # Count distinct FILES, not markers. The point of a minimum is
        # cross-FILE coverage; two markers in one file satisfied the old
        # count while proving nothing about any other file. Found by review.
        files = {e["path"] for e in entries}
        if len(entries) < rule.get("min_sites", 0):
            errors.append(
                f"fact:{fact} has {len(entries)} tagged site(s), REQUIRED says at "
                f"least {rule['min_sites']}. A marker was deleted or lost, or the "
                f"minimum was raised past what is tagged."
            )
        if len(files) < rule["min_files"]:
            errors.append(
                f"fact:{fact} is tagged in {len(files)} file(s) "
                f"({', '.join(sorted(files)) or 'none'}), REQUIRED says at least "
                f"{rule['min_files']}. A file was deleted or lost its marker."
            )
        if rule.get("claude_md") and not any(
            e["path"] == "CLAUDE.md" for e in entries
        ):
            errors.append(
                f"fact:{fact} has no site in CLAUDE.md. The live conclusion is "
                f"supposed to stay in the auto-loaded file as well as in "
                f"its reference doc."
            )

    # WEAK ANCHORS, reported and not failed. A needle satisfied by two or more
    # distinct lines in its window cannot tell which of them was edited. `@1`
    # on the headline is usually the fix. It is a warning because some are
    # unavoidable.
    #
    # Two limits. Hits are counted PER LINE while anchoring runs on the
    # joined window, so a needle satisfied only ACROSS a line break scores
    # zero here: that is "not auditable this way" and is reported separately.
    # And a site with exactly ONE satisfier is not weak by this measure even
    # when that line is not the authoritative one: only multiplicity is
    # machine-checkable.
    weak = []
    spans = []
    for fact, entries in sorted(sites.items()):
        for e in entries:
            lines = e["lines"]
            i = e["line"] - 1

            def hits_for(needle, span):
                n = normalise(needle)
                return [
                    j + 1
                    for j in range(max(0, i - span), min(len(lines), i + span + 1))
                    if needle_in(n, normalise(MARKER.sub("", lines[j])))
                ]

            needles = [nd for nd in split_needles(e["value"]) if normalise(nd)]
            # A needle that failed anchoring is already an error; reporting it
            # here too would print "not auditable for weakness" beside its own
            # failure. The gate used to sit above this pass and a comment here
            # claimed we were past it; moving the pass earlier made that false.
            needles = [nd for nd in needles if needle_in(normalise(nd), e["context"])]
            if not needles:
                continue

            per = {nd: hits_for(nd, e["span"]) for nd in needles}
            if any(len(h) >= 2 for h in per.values()):
                # Smallest window leaving exactly one satisfier for EVERY needle
                # of this marker. Per-needle hints could flip exit 0 to 1 when a
                # sibling disagreed -- the same class as the regression the
                # comment above records. Found by review, 2026-10-20.
                fix = next(
                    (
                        f"@{n}"
                        for n in range(1, e["span"])
                        if all(len(hits_for(nd, n)) == 1 for nd in needles)
                    ),
                    None,
                )
                for nd, h in per.items():
                    if len(h) >= 2:
                        weak.append(
                            f"  weak anchor: fact:{fact} at {e['path']}:{e['line']} "
                            f"({nd.strip()!r} satisfied by lines {h}) -- "
                            + (
                                f"{fix} leaves one satisfier for every needle here"
                                f" -- CHECK IT IS THE AUTHORITATIVE LINE; the count"
                                f" is machine-checkable and the choice is not"
                                if fix
                                else "no window isolates one; annotate it as deliberate"
                            )
                        )
            for nd, h in per.items():
                if not h:
                    spans.append(
                        f"  spans lines: fact:{fact} at {e['path']}:{e['line']} "
                        f"({nd.strip()!r}) -- satisfied across a line break, so "
                        f"multiplicity cannot be judged"
                    )

    if weak:
        print(f"\n{len(weak)} weak anchor(s), not a failure:")
        for w in weak:
            print(w)
    if spans:
        print(f"\n{len(spans)} needle(s) satisfied across a line break:")
        for sp in spans:
            print(sp)

    if errors:
        print("FACT CHECK FAILED\n", file=sys.stderr)
        for err in errors:
            print(f"  {err}\n", file=sys.stderr)
        return 1

    total = sum(len(v) for v in sites.values())
    print(f"fact check OK: {len(sites)} facts, {total} sites agree and are anchored.")


    for fact, rule in sorted(REQUIRED.items()):
        files = sorted({e["path"] for e in sites.get(fact, [])})
        print(f"  {fact:22s} {len(files)} file{'' if len(files) == 1 else 's'}: {', '.join(files)}")


    return 0


if __name__ == "__main__":
    sys.exit(main())
