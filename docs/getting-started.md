# Getting started

Clone-to-running for each of the four components. **Three of the four need
no espresso machine and no hardware at all** — only the firmware *flashing*
step does.

If you only want to read about the project, start with [the overview](overview.md).
If you are about to touch the machine, read `CLAUDE.md`'s invariants first —
they are safety rules, not style.

## Prerequisites

| Component | Needs | Version |
|---|---|---|
| server | Go | **1.27+** (`server/go.mod`) |
| web | Node + npm | **22** (what CI uses) |
| firmware (build) | PlatformIO | `pip install platformio` |
| firmware (host tests) | a C++ compiler | whatever `c++` is — clang++ on macOS, usually g++ on Linux. `make CXX=clang++` pins it |
| analysis | Python 3 + `pandas numpy matplotlib jupyterlab` | no manifest yet — install by hand |

## Server + web UI (the usual entry point)

The Go service embeds the built PWA, so the web build runs first.

```bash
cd web && npm ci && cd ../server && make web && go run ./cmd/espressolog
```

That listens on `:8080` and creates `espressolog.db` in `server/`, applying
all migrations. Both are flags: `-addr`, `-db`.

**It will be an empty database.** There is no seed or demo data in the repo,
so the UI comes up working but with nothing in it. Shots arrive from the
firmware over HTTP POST; there is currently no way to load a sample shot
without hardware.

## Web UI with hot reload

```bash
cd web && npm ci && ESPRESSOLOG_API=http://localhost:8080 npm run dev
```

**The `ESPRESSOLOG_API` part is not optional for outside contributors.** The
default proxy target is `espressolog.lan`, a scrubbed placeholder for the
author's LAN host, and without the override the UI loads but reports the
server link as down.

## Firmware

Building needs no board and no secrets:

```bash
cd firmware && pio run
```

The host-compiled logic tests are the fast way to work on the detector, the
display decode, the spool or the brew guard — no board, no machine:

```bash
cd firmware/test/host && make
```

**That builds with whatever `c++` resolves to, which is not what the
Makefile looks like it says.** `CXX ?= clang++` never fires: `?=` assigns
only when a variable's origin is `undefined`, and `CXX` already has origin
`default` from make's built-in rules. So the line is inert and you get
clang++ on macOS, g++ on most Linux. Both compile it. Pin one with
`make CXX=clang++` — a command-line assignment does override.

**Flashing is the one step that needs hardware**, and specifically this
hardware: an ESP32-S3-DevKitC-1 clone, N16R8 (16 MB flash, 8 MB octal
PSRAM). `platformio.ini` sets `memory_type = qio_opi` for it; on a different
module that setting boot-loops. You also need `firmware/include/secrets.h` —
copy `secrets.h.example` and fill in WiFi and the endpoint. It is gitignored
and must stay that way.

On a board flashed for the first time, run `format yes` once on the serial
console: the spool partition is never formatted automatically, and until
it is, no shot is kept
([architecture](reference/architecture.md)).

## Analysis notebooks

```bash
pip install pandas numpy matplotlib jupyterlab
cd analysis && jupyter lab 0f-noise-floor.ipynb
```

The notebook expects `analysis/espressolog.db`, which is gitignored and not
in the repo. Nothing fetches it for you: the first cell is **markdown**, and
under *"Refreshing the data"* it gives the author's manual `ssh`/`scp`
recipe, which will not work for you. Run the first *code* cell without that
file and sqlite silently creates an empty one, so the error you actually get
is `no such table: v_shot`.

**Point `DB` at a local database instead** — e.g. the `server/espressolog.db`
the steps above create, which has all migrations applied and therefore
the view. It will be empty, so the notebook runs and computes nothing. The
standalone scripts (`overshoot.py`, `session_warmup.py`) use only the
standard library; they read the same file, and `session_warmup.py` can read
a running server instead (`--api`).

## What CI checks

Five jobs on every push to `main` and every PR: `server` (vet + test),
`firmware-logic` (the host tests), `firmware-build` (`pio run`), `web`
(lint with `--max-warnings 0`, then build), and **`facts`**.

That last one is unusual and worth knowing about before you edit a
document. `tools/check-facts.py` asserts that every value carrying a
`fact` marker — an HTML comment naming an id and the value, which you will
see beside load-bearing numbers in `CLAUDE.md` and the hardware docs —
agrees everywhere it appears, across docs *and* source. Changing a tagged
number in one file and not the others fails the build.

(Do not paste a literal example of the marker into a file: the checker
scans raw text and does not care that it is inside a code span, so an
illustrative one registers as a real tag. That happened while this page was
being written.)

Run it locally:

```bash
python3 tools/check-facts.py
```

## A note on how this repo is written

Claims carry evidence grades (measured / datasheet / inferred / assumed), and
flattening those loses the point. Some load-bearing numbers are repeated
across documents on purpose; the tagged ones are tied together by the fact
markers above, and not every repeated value is tagged. The documents also
carry dated retractions (*"this said X until <date>"*). A cleanup that
reduces both is planned, and the state before it is kept at the
`archive/pre-cleanup` tag. Until then: add no new retraction notes, and leave
the existing ones where they are. The rules for a change are in
[CONTRIBUTING.md](../CONTRIBUTING.md).
