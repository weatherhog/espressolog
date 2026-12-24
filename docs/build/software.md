# Building and running the software

From a clone to a running server, web app and firmware build. **Only
flashing needs hardware**; everything else runs on a laptop.

For what the project looks like in use, see [the overview](../overview.md).
For the board the firmware runs on, see [the hardware guide](hardware.md),
and read [safety](safety.md) before anything touches the machine.

## Prerequisites

| Component | Needs | Version |
|---|---|---|
| server | Go | 1.27 or newer (`server/go.mod`) |
| web | Node and npm | 22 (what CI uses) |
| firmware, build | PlatformIO | `pip install -r firmware/requirements.txt` (the version CI uses) |
| firmware, host tests | a C++17 compiler | clang++ or g++ |
| analysis | Python 3; for the notebook pandas, matplotlib and JupyterLab | `pip install -r analysis/requirements.txt` |

## Server and web app

The Go service embeds the built web app, so the web build runs first:

```bash
cd web && npm ci && cd ../server && make web && go run ./cmd/espressolog
```

It listens on `:8080` and creates `espressolog.db` in `server/`, with all
migrations applied. Both are flags: `-addr`, `-db`.

**The database starts with no shots.** The schema seeds one machine, one
grinder and a first grind epoch, and shots arrive from the firmware by HTTP
POST. To see the web app with something in it before there is a board, stop
the server and, still in `server/`:

```bash
make sample && go run ./cmd/espressolog -db sample.db
```

`make sample` creates `sample.db` with twelve days of made-up shots, two a
day, each with a weighed dose, a bean, a grind setting and a tasting. They
go in as packed records through the same ingest handler the board posts
to, and bean, grind setting and tastings through the API the web app uses
(`server/cmd/sample`). The curves are drawn, not measured: they show what
the app does, and say nothing about espresso. It refuses to write into a
file that exists; delete `sample.db` to run it again.

To put the server on another machine, `make deploy` in `server/`
cross-compiles and copies it; `HOST` and `DEPLOY_GOARCH` are set on the
command line ([architecture](../reference/architecture.md#deploying)).

## Web app with hot reload

```bash
cd web && npm ci && ESPRESSOLOG_API=http://localhost:8080 npm run dev
```

`ESPRESSOLOG_API` is needed: the default proxy target is the placeholder
host `espressolog.lan`, and without the override the page loads and reports
the server link as down.

## Firmware

Building needs no board and no secrets:

```bash
cd firmware && pio run
```

The host-compiled tests cover the detector, the display decode, the upload
rules, the flash spool and the brew guard, with no board and no machine:

```bash
cd firmware/test/host && make test
```

They build with whatever `c++` is on the machine (clang++ on macOS, usually
g++ on Linux). `make CXX=clang++ test` picks one. The `CXX ?= clang++` line
in the Makefile has no effect, because make already has a default for
`CXX`.

### Flashing

This needs an ESP32-S3-DevKitC-1 with an **N16R8** module (16 MB flash,
8 MB octal PSRAM), and at least one Bookoo Themis scale to do anything
useful. `platformio.ini` sets `memory_type = qio_opi` for it; on
a different module that setting boot-loops
([board](../reference/board.md)).

1. Copy `firmware/include/secrets.h.example` to `secrets.h` and fill in the
   WiFi and the server address. The address is plain `http://host:port`,
   with no path and no trailing slash; with `https://` the live stream is
   off. The file is gitignored and must stay so.
   These values are only defaults for the first boot: the board stores them
   and they are then changed over the serial console, not by reflashing.
   The time zone is the exception: it is compiled in and defaults to
   Central European Time, so set `TIMEZONE_POSIX` if you are elsewhere.
   The scales can be bound here too (`SCALE_YIELD_MAC`, `SCALE_DOSE_MAC`).
   The board needs to reach an NTP server for its clock.
2. `cd firmware && pio run -t upload`.
3. Open the serial console with `pio device monitor` (115200 baud) on
   the native USB port. On a board flashed for the first time, run
   `format yes` once. The spool partition is never formatted automatically,
   and until it is, no shot is kept.
4. Switch on only the cup scale for the first boot, so that it is bound as
   the yield scale; bind the second one with `assign dose <mac>`.

**Never flash or reset the board while the machine is brewing**, and never
connect an earthed computer to a board that is on the machine
([safety](safety.md)). Opening the board's UART port resets it.

The serial commands and settings are in
[architecture](../reference/architecture.md#serial-commands).

Hostnames and addresses in this repository are placeholders
(`espressolog.lan`, `espresso.example.com`, `aa:bb:cc:dd:ee:01`). Put in
your own.

## Analysis

From the repository root:

```bash
pip install -r analysis/requirements.txt
(cd analysis && jupyter lab noise-floor.ipynb)
```

The notebook reads `analysis/espressolog.db`, which is gitignored and not
in the repository. Copy a database there, or point `DB` at one, for example
the `server/espressolog.db` from the steps above. Copy a database that is
in use with `sqlite3 <db> ".backup copy.db"`, not `cp`: the server
writes through a write-ahead log, and a plain copy can miss recent shots. Without the file sqlite
creates an empty one and the first query fails with
`no such table: v_shot`. With an empty database the notebook runs and
computes nothing.

`overshoot.py` and `session_warmup.py` need only the standard library. They
read the same file, or another with `--db`; `session_warmup.py` can read a
running server instead (`--api`).

All three look at one bean and one grind setting in one grind epoch at a
time, on one detector version (`session_warmup.py` pools the versions named
in `--detectors`), and default to the shots of the database their findings
came from. Options choose others, which is how the two scripts run on the
made-up shots of `make sample`. A fourth, `boiler_fit.py`, reads no
database: it fits the constants behind the boiler temperature to the
heat-up in the CSV beside it
([record format](../reference/record-format.md#boiler-sensor-an-approximate-temperature)).
The two on the sample shots:

```bash
cd analysis
python3 overshoot.py --db ../server/sample.db --bean "Sample Espresso" --dial 7.6 --detector 0a.9 --skip ""
python3 session_warmup.py --db ../server/sample.db --bean "Sample Espresso" --dial 7.6 --detectors 0a.9
```

What comes out describes the generator, not a machine. In the notebook the
same choice is `BEAN`, `DIAL`, `EPOCH` and `DETECTOR` in the first code cell
and `DROP_IDS` in the next; its text and its section on bean age are about
the measured shots.

## What CI checks

Eight jobs on every push to `main` and every pull request: `server` (gofmt,
vet, staticcheck, and the tests under the race detector), `vuln`
(govulncheck), `secrets` (gitleaks over the whole history, for credentials
and keys), `firmware-logic` (the host tests, plain and again under
AddressSanitizer and UndefinedBehaviorSanitizer), `firmware-build` (`pio
run`), `tools` (the Python tests in `tools/tests`, then ruff with the rules
in `ruff.toml`), `web` (lint with `--max-warnings 0`, the tests, then build)
and `facts`.

`facts` runs `tools/check-facts.py`. Some numbers that matter appear in
more than one file and carry a marker: an HTML comment with an id and the
value. The script fails when the copies of one id disagree, across
documents and source. Change a tagged number in one place and not the
others and the build fails.

Do not paste an example of the marker into a file. The script reads raw
text, so an example inside a code span counts as a real one.

`facts` also runs `tools/check-links.py`, which fails when a relative link
in a Markdown file points at a file or a heading that does not exist. It
does not fetch external links.

```bash
python3 tools/check-facts.py
python3 tools/check-links.py
```

What to run before a pull request is in
[CONTRIBUTING.md](../../CONTRIBUTING.md).
