# The display bus — J5

> **Normative on:** the J5 display bus — connector identification, the
> clock/data assignment, `Disp-P4`, **the protocol — I²C at address 0x00,
> OBSERVED 2026-10-31, to a driver INFERRED to be an AS1115 — and the
> transaction anatomy of the two frames**, the glyph table, the bit offsets, the blink rates,
> the power-on sequence, and what the displayed temperature actually means.
>
> **CLAUDE.md carries** the live conclusions in its `Display bus` stub: where
> to tap and with what, the pin table, clock-on-GPIO4/data-on-GPIO5 and its
> silent failure mode, never drive or load `Disp-P4`, parse the 67/66 pair
> rather than 133 bits, the protocol and driver and their grades, bit 114,
> the buttons, the two blink rates and the
> 600 ms threshold between them, and the narrow meaning of
> `boiler_temp_start_c`. Those change what you build; the captures,
> arithmetic and retractions below are what they rest on.
>
> **Changing a number here means grepping CLAUDE.md for it in the same
> commit.** `firmware/src/display.cpp` and `tools/decode-display-bus.py` are
> the implementations and win over both.

---

## Provenance — which machine, in which state

**The display shows a version string for ~3 s at power-on. The operator
reads it as `02.4` (2026-10-05); the bus writes `U2.4`** — digit bytes
`3E ED 33`, the last transaction of the power-on initialisation sequence,
in both boot captures (`-cold-boot.sr` and `-boot-version.sr`, starting
+1.10 s after the rails come up — the init sequence starts at +1.03 s and
this is its last write; see the power-on table). `3E` is segments
b c d e f, the `U` of this file's own glyph table, not the `0` (`7E`) the
same display draws at the start of every timer; `ED` is a `2` with its
decimal point lit; `33` is a `4`. **The main MCU's firmware writes it**:
the display driver is a register bank that shows what it was sent (see
*The protocol* below), so the string has an author now. `U` is the usual
seven-segment stand-in for `V`, which makes **`v2.4` the natural reading —
still an interpretation, but of a string with a known source.** Whether it
is the STM32 firmware's own version or something else is unrecorded.

*(Until 2026-10-31 this section said the string was "probably a firmware
version", that whether the display controller or the main MCU produced it
was unknown, and — in the power-on table — that "nothing on the bus
carries it". The bus carries it. The 2026-10-05 segment-pattern search
missed it because it looked for a leading `0` and for a `2` without its
point.)*

Recorded because every decode in this file came from **this machine in
this state**: the glyph table, the bit offsets, the decimal point at 114,
the 67/66 structure, the init sequence. If a future capture disagrees,
check whether `U2.4` still shows before assuming the protocol changed.

---

## The decode

**Display bus — DECODED 2026-09-28 (0b done).** Captures and the decoder
are in the repo: `analysis/captures/2026-09-28-display-bus-*.sr`,
`tools/decode-display-bus.py`. Read those before touching this again.

Probe at **J5** on the main control board, 4 pins. **The connector is
JST XH** — verified 2026-09-28 against the JST datasheet by measurement,
not by eye:

| Role | Part |
|---|---|
| Plug housing (on the machine harness) | `XHP-4` |
| Crimp contact | `SXH-001T-P0.6` (AWG 28–22) |
| Board header, top entry | `B4B-XH-A` |

Measured 12.3 mm wide across the latches (spec 12.3; EHR-4 is 12.0),
5.5 mm thick (spec 5.7; EH is 3.8 — the decisive one), pin span ~8 mm
(spec 7.5). Friction latch with ribs, which EH does not have.

**Sellers list these as "XH2.54". That is a misnomer — XH is 2.5 mm.**
The listings are the right part; anything actually specified as Molex
2.54 is not equivalent.

Sellers also print **"JST EH"** in spec tables for parts that are plainly
XH — seen 2026-09-30 on a LiPo balance extension whose own title said XH.
What the part is *for* is better evidence than what the listing calls it:
hobby LiPo balance ports are XH in all but a few outliers. **Confirmed
2026-10-01 on the mixed balance-extension pack that arrived: XH, as the
title said and the spec table denied.** Verify by mating, not by reading.

**Every connector on this board is XH**, including J2 (`BOTONE`, 5 pins →
`XHP-5` / `B5B-XH-A`) and J4 (flowmeter, 3 pins → `XHP-3` / `B3B-XH-A`).

**The headers are moulded `H JST`, and that marking does NOT mean EH.**
JST moulds it on XH headers too — it appears in the XH header drawing but
not in any extractable text, so a text search of the datasheet will tell
you the opposite. EH headers carry no such marking. The moulded number is
the circuit count, so `3 H JST` is a `B3B-XH-A`.

If a connector on this machine ever needs re-identifying, the one
measurement that separates XH from EH — they share pitch, pin span and
width to within 0.3 mm — is **depth**: plug 5.7 vs 3.8 mm, header shroud
5.75 vs 3.8 mm. Nothing else discriminates, which is why identifying this
from photographs failed repeatedly.

Its pinout, from the traced schematic in
`techdregs/Ascaso_Dream_PID_Electronics`:

| J5 pin | Net | Notes |
|---|---|---|
| 1 | VSS | ground — the pad with thermal-relief spokes into the copper pour |
| 2 | `ESD1` | **I²C SDA**, via U26 — the DATA line, → GPIO5. |
| 3 | `ESD4` | **I²C SCL**, via U26 and R24 — the CLOCK, → GPIO4. |
| 4 | `Disp-P4` | third signal — **bidirectional**, see below. Idle high; moves only at power-on, see below. |

**`ESD4` (pin 3) is the CLOCK. `ESD1` (pin 2) is the DATA.** Settled
2026-10-03 off the T-piece, after being unrecorded since 0b. The
discriminator is **the LOW period, not the high**: `ESD4`'s low took only
**two** distinct values across 5 s (65 and 66 µs — 1 MHz quantisation of
the documented 65.5 µs), against **31** for `ESD1`. Distinct *high* widths
separate nothing, because inter-frame gaps give the clock about as many as
the data line has (74 vs 92); an earlier draft of this paragraph offered
that as the proof and it does not work.

The conclusion stands on its own anyway: decoding with the pair the other
way round yields **zero** frames of 120 bits or more — longest run 9 bits
— against 363 clean 133-bit frames the right way round.

Note `tools/decode-display-bus.py` reads **column 0 as the clock**, so a
CSV captured as `D0=ESD1, D1=ESD4` must have its first two columns swapped
before piping in. Capturing `ESD4` on the lower channel number avoids
that.

**There is no +5 V on J5** — it is ground plus three signals. A constant-high
line on a logic analyser looks exactly like a supply rail, which is how it
got mislabelled first time round.

**`Disp-P4` is bidirectional — never drive it.** It reaches the MCU (net
`P16`) through a two-transistor pair: `P16` → R30 (100 R) → Q11
(PDTC143ET) → R31 (2.2 K) → Q10 → R32 (100 K) → the pin. One transistor
lets the MCU pull the line low, the other lets it sense the line being
pulled low from the display end. That topology only exists when both ends
talk on one wire.

**That hypothesis was WRONG — tested 2026-10-03 and disproven.** Across
**344 s of live bus** — idle, every button press, the whole `SET UP` menu,
both brew directions and a complete power cycle — `Disp-P4` produced
transitions in exactly one place: **25 edges in the 204.5 ms after the
supply rails come up**, starting 194 µs after `ESD1`/`ESD4` move. Nothing
anywhere else. Per file: 8/30/40/60/60/60 s with no edges at all, and 86 s
with those 25.

The full interval list, in µs, because a truncated version of it was
previously used to argue a conclusion it does not support:

    1, 187, 1, 34, 1, 18, 1, 13, 2, 1, 9, 1, 23, 1, 32, 1, 94, 1,
    2814, 1, 2, 2, 6, 201273

Twenty-four edges inside the first 3.25 ms look like **rail settling** —
*the last five of them, at +3.43 ms, do not: they are `Disp-P4` being driven
low 0.4 ms after SCL and SDA, see below (2026-10-31)*:
irregular, converging, and `ESD1`/`ESD4` glitch at the same instant but
settle within ~5 µs because they sit on 4.7 K pull-ups while `Disp-P4`
reaches the MCU through **R32 = 100 K**, twenty times the impedance. A
handshake would show a uniform bit period; this does not.

**The late edge does not fit that story, and it reproduced on a second
boot.** The quantity that reproduces is **its delay from the preceding
edge**, not the rails-to-last-edge span:

| Boot | delay from previous edge |
|---|---|
| `-cold-boot.sr` | **201.273 ms** |
| `-boot-version.sr` (2026-10-05, hot) | **201.3 ms** |

Agreement to ~30 µs on a 201 ms interval. **Quote that, not the 204 ms
span**, because the span bundles in the settling burst, which does *not*
reproduce: the cold boot had **24** intervals inside the first 3.2 ms, the
2026-10-05 boot had **2**. The surrounding noise varied by an order of
magnitude while the late edge landed within 30 µs — which is itself the
argument that it is a real event rather than more settling.

**n = 2.** Observed on both boots so far; that is not "every boot". Still
no known cause, nothing has been seen to respond to it, and one edge is
still not a protocol. Note also `-flush-timer.sr` carries 4 `Disp-P4` edges
mid-flush, so it is not purely a boot phenomenon.

**Read off the level rather than the edges, the late edge is the END of a
201 ms LOW.** Measured from the first edge on any line: `Disp-P4` is high
from ~+0.4 to +3.4 ms, is driven low at +3.43 ms cold / +3.48 ms hot, stays
low, rises at +204.71 / +204.74 ms, and is high in every sample afterwards
— both boots. **It goes low ~0.4 ms after SCL and SDA are both driven low**
(see the power-on table), so it is not settling at the rails: three lines
pulled low within half a millisecond looks like the MCU initialising its
pins. On the cold boot the last five of the "twenty-four" settling edges
above are that fall, not settling. *(Added 2026-10-31, first as "settles
low at the end of the settling burst (+3.2 ms cold, +3.0 ms hot) … rises at
+204.5 / +204.3 ms" — figures measured from the first `Disp-P4` edge, a
different base from the power-on table's, which put `Disp-P4` ahead of SCL
when it is 0.4 ms behind.)*

**Is it the AS1115's `IRQ`?** The 2026-10-31 identification of the display
driver (see *The protocol*) makes that the obvious reading of a line that
reaches the MCU through a sensing transistor: the AS1115 pulls `IRQ` low
when its debounced keyscan registers change and releases it when they are
read. **The captures say no, or at least not as the datasheet describes
it**: across `-buttons.sr`, `-buttons-separated.sr` and `-setup-menu.sr` —
130 s and **79 changes of the KEYA/KEYB pair** (32 + 20 + 27, counted
2026-11-01 from sigrok's `i2c` data-read annotations; "more than twenty
presses and releases" until then), every one of them visible in the
67-bit frames — `Disp-P4` has **zero** edges
and sits high throughout. With the mainboard polling the keyscan every
41 ms, a key change should have pulled it low for up to 41 ms, which a
1 MHz capture cannot miss. Either it is not the `IRQ`, or the `IRQ` is not
behaving as documented (self-addressing and blink, the two things the
datasheet says disturb keyscan, are both left off by the init sequence).
**UNRESOLVED**, and the operational rule does not depend on it: never
drive it, never load it.

Note also that `2026-09-28-display-bus-flush-timer.sr` carries **4**
`Disp-P4` edges — two 1 µs glitches at 47.959 s and 48.235 s, mid-flush —
so "silent whenever the machine is doing anything" is not quite true
either.

So: not the button line, not the display answering, and silent whenever the
machine is actually doing anything. Branched to a test point, terminated at
nothing.

**The buttons are in the 67-bit frames instead** — the short frames this
file previously wrote off as carrying nothing. Two bits, active low:

| Bit | Button | Effect |
|---|---|---|
| 49 | LEFT | enters programming (`PrG`), then **decreases** |
| 58 | RIGHT | **increases** |

**Four** distinct 67-bit payloads exist: neither bit low, 49 low, 58 low,
and **both low** — the last seen 2026-10-03 during the `SET UP` entry
gesture, which is the only thing that presses both at once. Press and
release timings matched the operator's account across three sessions, so
the bit-to-button mapping is confirmed.

Semantics are from the **Ascaso Dream PID user manual**, not inference —
two earlier drafts of this paragraph guessed and one of them guessed wrong:

- **bit 49 = the LEFT button** (manual's #22). Pressing it enters
  temperature programming: the display renders **`PrG`**. Further presses
  **decrease** the setpoint.
- **bit 58 = the RIGHT button** (#23). **Increases** the setpoint.
- **Three seconds of inactivity** returns the display to normal.
- **23 held while 22 is pressed, ~3 s** opens the main `SET UP` menu — 22
  scrolls parameters, 23 shows the options under each. **Confirmed
  2026-10-03**, including the both-bits-low payload.

This matches the captures: five short right-button presses alone did
nothing, because programming mode had not been entered; five short left
presses each rendered `PrG`; and in the first session, with the mode open,
holding right ran 95 -> 120 in 41 ms steps and holding left brought it
back.

**`PrG` on the display means the brew temperature is being changed** —
which is the event that silently invalidates an 0f noise-floor run, and
the reason any of this is worth logging.

**This costs nothing to log.** Same two wires, same two GPIOs, no divider
on the bidirectional line, no extra pin — the short frames were already
arriving and being discarded. `Disp-P4` can stay an unterminated test
point.

**THE DISPLAY BLINKS FOR TWO DIFFERENT REASONS, AT DIFFERENT RATES.** Only
one of them is a setpoint edit, and the firmware distinguishes them by
period alone — so the period is load-bearing. *(From 0.9.9; see below the
table for what the code did before.)*

| State | blank-to-blank | `display.cpp` |
|---|---|---|
| **Setpoint being adjusted** | **~410 ms** (2.44 Hz, 0.204–0.210 s per half-cycle) | latches `setpoint_touched` ✓ |
| **Steam, and cooling afterwards** | **1.021–1.101 s** (measured over 100 intervals) | does **not** latch ✓, shown value is `Mode::TARGET` *(from 0.9.9; latched before — see below)* |
| `BLINK_WINDOW_US` | **600 ms**, sitting between them | |

The guard band is **414 → 1020 ms**, and 600 ms sits inside it with
**186 ms below and 420 ms above**. So a decoder that measured the
blank-to-blank interval would not latch on steam, and would on a setpoint
edit. **The threshold was chosen before anyone knew the steam blink
existed**; this is the measurement that justifies it rather than luck.
`2026-10-05-display-bus-steam.sr`, 102 blank onsets.

**UNTIL FIRMWARE 0.9.9 `display.cpp` DID NOT MEASURE THAT INTERVAL — found
2026-11-13, when a short steam start/stop latched `SETPOINT-TOUCHED` with no
button touched.** It latched when two BLANK FRAMES arrived within
`BLINK_WINDOW_US`, and frames are ~41 ms apart, so any blank lasting two
frames latched; steam's shortest blank (0.156 s) is about four. **Every steam
cycle latched**, and this table said "does not latch ✓" all the same — the
measurement was right; the claim that the code used it was not. The cost:
`store.go` stops carrying brew temperature and pre-infusion forward from a
latched shot, so shots from earlier firmware may have NULLs for that reason.

**0.9.9 measures between blank ONSETS** (`display.h`, `BLINK_WINDOW_US`):
an onset is the first blank after a value shown for at least 120 ms
(`MIN_SHOWN_US`); under 600 ms between onsets is an edit (latch,
`SETPOINT`); 600 ms to 1.6 s is the slow blink (`TARGET`, no latch); 1.6 s
with no blank ends a blink — checked on every shown frame and in `poll()`,
so a machine switched off mid-blink does not leave one armed.

**The guard is in TIME because a setpoint blink can send ONE frame for the
shown value**, then nothing until the next blank ~209 ms later
(`2026-10-03-display-bus-buttons.sr`, 6.150 → 6.359 s). Not every shown
phase is one frame: steam's carry 10–11 (48.795–49.271 s in the steam
capture), and a held-button ramp shows unbroken for seconds. A guard counting two
shown frames was tried first, and the replay showed it stopped real edits
being recognised. A glitch frame inside one of steam's blanks is followed
by the next blank 41 ms later, so it is rejected.

**Replayed, all twelve display captures in `analysis/captures/`, through
the old and new decoders:** the steam capture latches on the old and not
the new, and its blinks decode as `TARGET`. In `buttons`, all four edits
latch on both; **three are recognised ~0.4 s later than before** (6.359,
15.820 and 18.440 s against 5.986, 15.447 and 18.020 s — the new decoder
waits for the second onset, the old one fired on the second blank frame),
and the fourth at the same moment on both (21.718 s), because a lone blank
at 21.460 s gives the new decoder its first onset. `setup-menu`
latches on both with one frame decoded differently; `buttons-separated`
latches on both through `PrG` and decodes identically; the other eight
decode identically with no latch. `display_test.cpp`: cases 15, 18 and 19
were rewritten for onsets; 20–23 pin the long blank, the steam blink, an
edit after steam and a stale onset; 25–29 the glitch frame, expiry with the
bus silent across a `micros()` wrap, an edit clearing the steam blink, a
`loop()` stall mid-blink, and a dropped frame mid-edit; and 24 (numbered 20
until then) the attach guard against blips.

**Use the interval, never the blank duration.** Steam blanks average longer
(0.550 s against a setpoint edit's 0.204 s), which looks like a cleaner
discriminator — but steam's **shortest blank is 0.156 s, shorter than the
setpoint blank**, so duration would misfire. The interval does not. This
choice is deliberate.

One interval of the 102 is **5.77 s** — the gap between the `165` and ` 95`
blink regimes. Harmless (it is also > 600 ms) but it is why the quoted
1.021–1.101 s range covers 99 intervals, not 100.

While adjusting, the display blanks **entirely** (all three fields zero)
and comes back. The steam blink does the same thing more slowly, which is
why period is the only discriminator available — and why the pre-0.9.9
two-frame rule could not discriminate at all.

**What blinking means is "showing a target it has not reached":** during a
steam cycle the display blinks **`165`**, and after steam is released it
blinks **`95`** while the boiler cools back down. Contrast the warm-up from
cold, which shows the *actual* temperature climbing and does **not** blink
at all. That asymmetry is unexplained.

**The J5 conditioning is NOT described here.** The divider values and the
`Disp-P4` prohibition are live conclusions and stay in CLAUDE.md; the corner
arithmetic is in `docs/reference/taps-and-dividers.md`. This file is about what the bus
says, not about how to get it into a GPIO safely.

Two traps, both of which cost time on 2026-09-28:
- **Ground is pin 1, the spoked pad.** The square-pad-is-pin-1 convention
  does NOT hold on this board. **The square pad is pin 4** (`Disp-P4`) —
  established 2026-10-03: spokes at one end of J5, square at the other,
  two plain pads between. So either end identifies the connector, and the
  square one marks the line that must never be driven.

  Wire colours say nothing — the harness is red/black/red/black because it
  was cut from two 2-wire reels, and ground lands on a red one. Its order,
  from the spoked pad: **red (1, VSS), black (2, ESD1), red (3, ESD4),
  black (4, Disp-P4)**. Useful for orienting the harness once unplugged,
  but only in combination with the pads — two of the four are red.

  **A replacement lead has its own colours and they will not match.**
  Derive the mapping instead: hold the lead's male end in the orientation
  it plugs in, see which housing end lands on the spoked pad (that is
  position 1), then meter position-to-conductor. Pin 1 is also the only one
  with continuity to the ground pour, which is an independent check that
  needs no convention at all.

  **The T-piece lead built 2026-10-03** (3S balance extension, three black
  and one red) maps **red → pin 4, `Disp-P4`**. The three blacks follow by
  position counting away from red: furthest from red is pin 1 `VSS`, then
  pin 2 `ESD1`, then pin 3 `ESD4` adjacent to red. Convenient accident
  worth keeping if this is ever rebuilt: **the one visually distinct
  conductor is the one that must never be driven.**
- Both decoded signals idle high on the 4.7 K pull-ups, as the schematic
  predicted.

---

## The protocol — I²C, to an AS1115 at address 0x00

<!-- fact:display-bus-driver@1 AS1115|address 0x00 -->
**The bus is I²C, to an AS1115 LED driver with keyscan at address 0x00.**

**I²C is OBSERVED** — 2026-10-31, from the existing captures alone, no
new hardware contact. Every transaction on the bus starts with SDA falling
while SCL is high, ends with SDA rising while SCL is high, carries
nine-clock bytes whose ninth bit is the receiver's ACK — low, except the
master's NACK after the last byte of a read — and changes SDA only while
SCL is low, apart from the STARTs and STOPs. The slave address is `0x00` in every transaction of
every capture. Something on the display end answers: a key byte goes from
`FF` to `BF` while a button is held, so the slave is driving SDA.

**The AS1115 is INFERRED** — the captures cannot read a part marking. The
identification rests on six independent matches to the datasheet
(`AS1115_Datasheet.pdf`, ams, rev 1.08) and one external observation:

| What the bus does | AS1115 datasheet |
|---|---|
| addresses `0x00`, write and read | factory-set slave address `0000000`; self-addressing is never enabled here |
| writes register `0x01`, then three bytes | Digit 0 is `0x01`; the register address auto-increments per data byte (Fig. 22) |
| writes pointer `0x1C`, repeated START, reads two bytes, NACKs the second | KEYA is `0x1C`, KEYB `0x1D` (Table 13); the Fig. 23/24 read sequence |
| digit bytes are `DP a b c d e f g`, MSB first | no-decode format, Table 11: D7 = DP, D6 = A … D0 = G |
| a held button clears bit 6 of a key byte; idle bytes are `FF` | keyscan: open = 1, short = 0, 20 ms debounce |
| the boot sequence writes `0x0E`, `0x0C`, `0x09`, `0x0A`, `0x0B`, `0x0F` with values the register tables give a meaning to | Feature, Shutdown (`0x80`/`0x81` are its keep-feature-register variants), Decode, Intensity, Scan-limit, Display-test |

The external observation: **ccce4 on kaffee-netz**, who repairs these
display boards (Ascaso `I.3959`), identifies the chip on them as an AS1115
and reports the machine will not run with the display unplugged. That is
the report that reached this repo on 2026-10-31 and prompted the re-test;
the community mainboard schematic (`techdregs/Ascaso_Dream_PID_Electronics`,
page 3) agrees in shape — 4.7 K pull-ups to +5 V on both lines and 100 R
series resistors from the PB7/PB8/PB9 group. **No chip on this machine's
display board has been read.** That is what holds the identification at
INFERRED, and reading the marking is the one thing that would promote it.

**What this file said until 2026-10-31, and why it was wrong.** It said
*"It is not I²C. Plain synchronous serial: clock ~9.9 kHz (high 36 µs, low
65.5 µs), data sampled on the rising edge and stable across a whole clock
period."* and *"Beware: sigrok's `i2c` decoder happily "decodes" this as
endless writes to address 0x00 — that output is the symptom of a wrong
guess, not a result."* (emphasis dropped). The output was the result. The argument that
dismissed it was never written down; the trap is easy to reconstruct. 67
and 66 are not multiples of 9, so neither "frame" parses as I²C bytes —
until you see that each frame is **three transactions**, and that a decoder
counting SCL rising edges counts **one extra edge per transaction**: the
master raises SCL with SDA low to set up the STOP, and that is a bit to an
edge counter and nothing to I²C. The repeated START in the keyscan read
costs one more edge the same way. Three STOP set-ups in the digit frame,
three plus a repeated-START set-up in the keyscan frame: 66 − 3 = 63 and
67 − 4 = 63, seven bytes each, and the arithmetic closes. `0x00` as an
address looked like a null result; it is the AS1115's factory address. The
protocol was dismissed on arithmetic that was off by three and four.
*(A first draft of this paragraph said "three extra edges" for both
frames; 67 − 3 is not a multiple of nine, and the 67-bit table below had
the fourth edge at bit 38 all along.)*

### Anatomy of the two frames

Bit numbers are this repo's: SCL rising edges counted from the first edge
after a ≥ 1 ms gap, 0-based, as `display.cpp` and
`tools/decode-display-bus.py` count them. `S` START, `P` STOP, `Sr`
repeated START, `A` ACK, `N` NACK. **Every payload transaction — each
frame's third — is preceded by two empty writes**: START, address `0x00` +
W, ACK, STOP, ten edges each.

**66-bit frame — the digit write.** `S 00 A · 01 A · d0 A · d1 A · d2 A · P`

| bits | what |
|---|---|
| 0–9 | empty write 1 |
| 10–19 | empty write 2 |
| 20–27, 28 | address `0x00` + W, ACK |
| 29–36, 37 | register `0x01` (Digit 0), ACK |
| 38, **39–45**, 46 | Digit 0: decimal point, **segments a–g — the hundreds field**, ACK |
| **47**, **48–54**, 55 | Digit 1: **decimal point — "bit 114"**, **a–g — tens**, ACK |
| 56, **57–63**, 64 | Digit 2: decimal point, **a–g — units**, ACK |
| 65 | SCL raised with SDA low to set up the STOP; the STOP itself is on that high |

**67-bit frame — the keyscan read.** `S 00 A · 1C A · Sr 01 A · KEYA A · KEYB N · P`

| bits | what |
|---|---|
| 0–9, 10–19 | the two empty writes |
| 20–27, 28 | address `0x00` + W, ACK |
| 29–36, 37 | register `0x1C` (KEYA), ACK |
| 38 | SDA released high ahead of the repeated START; the Sr is on that high |
| 39–46, 47 | address `0x00` + R (`0x01` on the wire), ACK |
| 48–55, 56 | KEYA, ACK — **bit 49 is D6, the segment-A key node: LEFT** |
| 57–64, 65 | KEYB, NACK — **bit 58 is D6, the segment-A key node: RIGHT** |
| 66 | STOP set-up edge |

The merged 133-bit frame is the 67 followed by the 66, so the digit fields
land at 106/115/124 and the point at 114 — as this file has always said.
The two button bits are the same key node on the two scan lines.

**Timing** (static capture, 2 MHz): SCL high 35.5 µs, low 65.5 µs —
9.9 kHz at 35 % duty. SDA changes up to ~6.5 µs after SCL falls and at
least 58.5 µs before it rises again; the only SDA edges during SCL-high
are the STARTs and STOPs. *(A first draft said "0.5–1.5 µs after … no less
than 62 µs before", read off a sample rather than the whole capture.)* That is I²C's data-valid rule, and "sampled on the
rising edge, stable across a whole clock period" was a correct description
of it from the receiver's side. Inside a frame the STOP and the next START
share one SCL high of ~137 µs — STOP ~37 µs after SCL rises, START 65 µs
later, SCL falling 35.5 µs after that — which is why SCL never idles low
between transactions *(a first draft called the 65 µs bus-free time the
SCL-high rest)*; between frames both
lines idle high on the 4.7 K pull-ups.

**Every regular frame in the repo fits.** A census of all twelve display
captures, 21,543 gap-delimited frames: **21,467** — 15,307 merged, 5,816
keyscan reads, 344 digit writes — match the two anatomies above edge for
edge, with only the payload bytes varying. The other 76 are the 64 bare
clock pulses at power-on (32 per boot), the two boot sequences (two frames
each), two rail-settling scraps at the instant the rails come up, a keyscan
read with one stray leading edge, a merged frame missing its first eleven
edges at capture start, a read cut off at capture end, and three shorter
scraps at capture edges. Reproduce with stock tooling; no script
from this repo is needed:

    sigrok-cli -i analysis/captures/2026-10-03-display-bus-setup-menu.sr \
      -P i2c:scl=D1:sda=D0 \
      -A i2c=start:repeat-start:stop:ack:nack:address-write:address-read:data-write:data-read

(`scl=D0:sda=D1` for the 2026-09-28 files — the channel mapping is in
`analysis/captures/README.md`.)

### What it does not settle

- **The two empty writes before every payload transaction.** START,
  `0x00` + W, ACK, STOP — twice, always, before each of the init
  sequence's writes too. SDA is low
  from the START to the STOP set-up, so **whether that ACK is the slave's
  or the master's own SDA still held low cannot be told from a capture.**
  A device-ready probe is the obvious guess; nothing tests it.
- **Which MCU pins, and whether the I2C1 peripheral drives them** —
  CLAUDE.md's pin-table question. Still open, and I²C does not narrow it:
  on the F030x8 both PB6/PB7 and PB8/PB9 carry I2C1 under AF1 (PB7 is
  `I2C1_SDA`, PB8 `I2C1_SCL`), so PB7/PB8 is a hardware pairing as much
  as PB8/PB9 is — **provided PB8 is the SCL (`ESD4`) net**. PB8 is in
  both candidates and is SCL in both pairings; if it carried SDA, neither
  pairing would be the peripheral. The 35 % duty cycle and the empty-write habit fit a
  peripheral or a bit-bang. *(A first draft leaned to "hardware I2C1 on
  PB8/PB9" on the false premise that PB7/PB8 could only be a bit-bang.)*
- **Whether `Disp-P4` is the AS1115 `IRQ`.** See the `Disp-P4` section
  above: the captures argue against it. The meter check that tests it,
  and the chip-marking read that would grade the AS1115 OBSERVED, are in
  `docs/phase-0-status.md`, under *Open, and gates nothing*.
- **The 32 bare SCL pulses** before the init sequence, and the 408 ms of
  driven-low SCL before them — power-on table.

### What changes for the firmware: nothing

`display.cpp` keys on frame length and reads segment bits by offset. It has
never needed to know what the protocol was called, and the fit above is the
reason not to touch it. The comment headers in `firmware/src/display.h` and
`tools/decode-display-bus.py` said "NOT I²C" until later on 2026-10-31 and
now say what this section says; no code changed. The host test's "timer
flag" wording stands — functionally the bit is one.

---

**The bus sends two frames, 67 bits then 66 bits, about every 41 ms.** The
67-bit frame carries the button state — a read of the two keyscan
registers; the 66-bit frame carries the digits — a write of the three
digit registers. Each is three I²C transactions; see the anatomy above.

**A "133-bit frame" is a merge artefact, not a frame.** The gap between the
pair usually falls under the 1 ms idle threshold both the decoder and
`display.cpp` use to split frames, so they arrive glued together — and 67 +
66 = 133. Verified 2026-10-03: every 133-bit frame's **first 67 bits**
match a standalone 67-bit payload, in all nine captures. The **last 66**
match a standalone 66-bit payload 141/141 in `-95c-poweron.sr`; that half
cannot be checked in `-buttons-separated.sr`, which contains no standalone
66-bit frames at all, so an earlier "604/604" here was meaningless. When the gap happens to
run long the pair splits properly, which is all the stray "66-bit frames"
ever were, and **both decoders silently discard them, losing that digit
reading**. Within the merged frame the digits sit at 106/115/124, which is
39/48/57 of the 66-bit frame.

**How often the pair splits tracks heater activity, not wiring.** Measured
within a single capture (`2026-10-03-display-bus-flush-timer.sr`): 1.18 %
idle before a flush, 3.62 % during it, 5.19 % settling, **6.56 % while the
boiler recovers**, and 8.26 % in a separate capture of a machine heating
from cold. Across files at comparable states the divider makes no
difference — 1.10 % unshunted against 1.18 % shunted, both idle at
temperature. An earlier note here credited the shunts; that was a confound
between captures taken at different boiler states.

So a parser that keys on 133 bits throws away up to ~8 % of digit readings
exactly when the machine is working hardest. **Parse the 67/66 pair
directly rather than relying on a gap threshold.**

**sigrok's `i2c` decoder reads this bus correctly** — writes to address
0x00, and the keyscan reads from it, are what it carries. *(From 2026-09-28 to 2026-10-31 this line read
"that output is the symptom of a wrong guess, not a result." The guess that
was wrong was ours.)*

**The display is not digits-only.** Observed vocabulary, all measured
2026-10-03 (`analysis/captures/2026-10-03-display-bus-setup-menu.sr`):

| Glyph | abcdefg | Seen in |
|---|---|---|
| `0`–`9` | — | temperature, shot timer |
| `P` | 1100111 | `PrG`, `UP` |
| `r` | 0000101 | `PrG`, `Pr`, `Cr` |
| `G` | 1011110 | `PrG` |
| `E` | 1001111 | `SET` |
| `t` | 0001111 | `SET` |
| `U` | 0111110 | `UP`, `Ud`, `U` |
| `d` | 0111101 | `Ud` |
| `C` | 1001110 | `Cr` |
| `F` | 1000111 | `OFF` |
| blank | 0000000 | leading field, blink |

**Two letters are indistinguishable from digits. This is the display's
limitation, not the decoder's:** `S` is the same seven segments as `5`, and
`O` the same as `0`. So the `SET UP` banner arrives as `5Et`/`UP `, and the
stand-by parameter as `0FF`. Only context can tell you which was meant.

Still unobserved: **`n`**, needed for the `ON` value of the timer
parameter. It appears only in a parameter *value*, which means pressing
button 23 inside the menu and changing a setting.

**Bit 114 is the DECIMAL POINT of the middle digit — D7 of the AS1115's
digit-1 byte — and it is the most useful thing in the frame after the
digits, because the machine lights it in exactly the brew-timer frames:
the display reads `16.9`, not `169`.** *(This file called it a "TIMER-MODE
FLAG" from 2026-10-05 to 2026-10-31. Functionally it still is one;
physically it is a lit segment.)* Of the six bits around the digit fields,
113/122/123/131/132 are always zero in digit frames — 113, 122 and 131 are
the slave's ACKs, 123 is the units digit's decimal point, 132 is the SCL
edge that sets up the STOP — but 114 is set in **exactly** the brew-timer
frames and clear in **every** temperature frame:

| Capture | bit 114 set | clear |
|---|---|---|
| `-flush-timer.sr` (2Cup) | 492, all `001`…`210` | 619, all ` 95` |
| `-1cup-clean.sr` | 307, all `001`…`105` | 878, all ` 95` |
| `-buttons.sr` | 0 | 363, incl. the ` 96`…`120` setpoint ramp |
| `-setup-menu.sr` | 0 | 803, incl. `0FF`, `Ud`, `Pr` |
| `-cold-boot.sr` | 0 | 1593 |

So the machine tells you outright whether a three-digit reading is a timer
in tenths or a temperature ≥ 100 °C. `display.cpp` **used** to guess, with
a 1.5 s staleness heuristic; it now reads the bit (firmware 0.8.0). The
test is a pair of real frames that both read `100` — one captured during a
flush, one while the setpoint was ramped past 100 °C.

**The decimal point IS in the frame format — D7 of each digit byte, bits
105 / 114 / 123 of the merged frame — and this file said the opposite from
2026-10-05 to 2026-10-31.** That draft looked for it in the gap bits
113/122/123/131/132, counted them zero in 2784 digit frames (577 boot +
2207 warm-up; the steam capture agrees), and concluded "not in the frame
format". Three of those five are ACK slots, one is the STOP set-up edge,
and only 123 is a decimal point — the units digit's, never lit. The one
that IS lit, 114, the same draft had already named a flag. The counted
negative stands as a measurement; the inference from it does not. (The
draft before that one had said "no decimal point observed", wrong for the
simpler reason that no brew had been captured yet.)

Across all twelve captures the only decimal-point bit ever set is 114: in
every timer frame (`00.0` … `16.9`, `21.0`) and in the `U2.4` the boot
sequence writes. **105 and 123 are set in no frame at all.** The point is
lit by the mainboard, byte by byte, like every other segment.

**And the power-on string is on the bus** — see *Provenance* at the top.
The 2026-10-05 search for the `0`/`2`/`4` segment patterns found nothing.
The leading `U` explains the `0`; the `2`'s seven segments are in `ED`
whatever its point bit, and the `4` was nine bits after it, so why the
search missed those two is unknown — its code is not in the repo. *(A
first draft blamed the point on the `2`.)*

Consequence: the operator's `E.01` reading may be punctuation, as the
manual's `E01` suggests — or a lit point on the leading digit, which this
display can do and no capture has caught. Open.

**The loose end about bit 132 is closed.** It is set in the 564-bit init
burst because, counting from the burst's first edge, bit 132 is the LSB of
the register-address byte `0x01` in the init sequence's blank-digits
write — its fourth write, the burst's ninth transaction once the empty
writes are counted — at bits 116–161 from the burst's first edge. It is zero in every 133-bit frame
because there it is the STOP set-up edge, which the master drives low.

**The `SET UP` menu**, entered by holding 23 while pressing 22 for ~3 s,
scrolls with 22 in this fixed order: `Ud` (units C/F), `Pr` (pre-infusion
0–5 s), `Cr` (timer ON/OFF), `OFF` (stand-by OFF/0.5/1/2 h), `U` (offset
between set and displayed temperature). Three seconds idle saves and exits.
**Do not hold 23 alone for three seconds — that is `PrS`, an immediate
factory reset.**

Three 7-segment digit fields, MSB = segment a, order abcdefg:

| Field | Bits in the 133-bit frame |
|---|---|
| hundreds / leading (blank when idle) | `[106:113]` |
| tens | `[115:122]` |
| units | `[124:131]` |

**Power-on sequence**, every time measured from row 0 — the first edge on
any line, 4.022235 s in the cold boot and 56.336406 s in the hot one — from
genuinely off in
`analysis/captures/2026-10-03-display-bus-cold-boot.sr`:

| From rails up | What happens |
|---|---|
| 0 | all three lines leave 0 V; `ESD1`/`ESD4` rise on their 4.7 K pull-ups within ~1 µs — **and stay high only ~3 ms**, see the +3.0 ms row |
| +194 µs | `Disp-P4` starts settling, taking ~250 µs — see the `Disp-P4` section **above** (rail settling, R32 = 100 K against the 4.7 K pull-ups). *(This said "see below" and the explanation is ~325 lines above it.)* |
| **+3.0 ms** | **SCL and SDA driven LOW together** — SDA 8 µs after SCL, at +3.04/+3.05 ms cold and +3.08/+3.09 ms hot. |
| **+3.4 ms** | **`Disp-P4` driven LOW**, ~0.4 ms after SCL and SDA on both boots (+3.43 ms cold, +3.48 ms hot) — and on the cold boot that fall carries the last five edges of what this file counted as the settling burst. Three lines going low in the same half-millisecond and released at three different times looks like MCU pin initialisation, which is a different story from rail settling and from a keyscan interrupt. |
| +204.7 ms | `Disp-P4` released HIGH, for good (+204.71 ms cold, +204.74 ms hot) — the ~201 ms low pulse described in the `Disp-P4` section. |
| +305.6 ms | SDA released HIGH (+305.55 ms cold, +305.57 ms hot), and high until the init sequence. |
| +411.4 ms | SCL released HIGH (+411.41 ms cold, +411.43 ms hot): the first edge of the pulse train. |
| +0.41 to +0.93 s | **32 bare SCL pulses, SDA high throughout** — the same on both boots. Two groups of 16 at 99 Hz (5.04 ms high, 5.04 ms low): the first is high pulses from a low baseline, the second low pulses from a high baseline, and SCL stays HIGH for the 207 ms between them. SCL idles HIGH after. Not I²C transactions; a bus-recovery toggle or GPIO initialisation is the obvious guess and nothing tests it. *(Called "32–33 single-bit blips" until 2026-10-31. A frame parser on the hot boot does see 33 single-edge frames, because the rail rise at +0.4 ms is one too; the pulses are 32.)* |
| **+1.03 to +1.11 s** | **The AS1115 initialisation sequence: twelve I²C writes**, each preceded by the usual two empty writes — the "48-bit frame" (one write) and the "564-bit burst" (eleven) of earlier drafts, split only by a gap. In order: Feature ← `02` (reg_res: reset all control registers except Feature itself) · Shutdown ← `00` (shutdown, and with D7 clear it resets Feature to default too) · Feature ← `04` (HEX decode select — moot, decode is off next) · Digits 0–2 ← `00 00 00` (blank) · Decode ← `00` (no decode: raw segments) · Intensity ← `06` · Scan-limit ← `02` (digits 0–2: a three-digit display) · Display-test ← `00` · Shutdown ← `80` then `81` (normal operation, feature register kept) · Intensity ← `07` · **Digits 0–2 ← `3E ED 33` = `U2.4`**. Byte-identical on both boots. Anything parsing *frames* here gets garbage; parsing *transactions* gets this. *(Until 2026-10-31: "irregular bus activity, not frames … plausibly display-controller init".)* |
| **~+1.1 s to +4.1 s** | **THE BUS IS SILENT — no transactions for ~3 s** — and the display shows **`U2.4`** throughout, because an AS1115 holds its digit registers and multiplexes the LEDs itself. The string was written once, at +1.10 s (the write's last edge is at +1.11 s), and stays until the mainboard blanks it at +4.12 s — about 3.0 s on the glass. *(Until 2026-10-31 this row said the display showed "`02.4`, the firmware version, with a decimal point — and nothing on the bus carries it". The bus carries it; see Provenance.)* |
| +4.1 s | normal 67/66 framing begins |
| +4.12 s | blank |
| +4.63 s | **`  0`** |
| +4.69 s | the first real reading |

**`  0` is a boot transient, not a boiler reading**, and it is present on
both boots — cold (+4.1/+4.6/+4.7) and hot (+4.116/+4.627/+4.694,
2026-10-05). An earlier draft of this table claimed the hot boot skipped it
and told readers to drop the step; that was wrong, and wrong because
`tools/decode-display-bus.py` discards 66-bit frames (`MIN_FRAME_BITS =
120`) and both the blank and the `  0` arrive in 66-bit frames. **If you are
checking boot behaviour, do not use that tool.**

What boiler state *does* change is what comes next: a cold machine climbs
from the forties, a hot one is already at its reading.

**There is no lamp test and no ` 88` phase at boot** — that much is
measured. `-95c-poweron.sr` was taken mid-warm-up, not at power-on, so
whatever it shows is not a boot state.

**The ` 88` is SOLVED — 2026-10-05**, by capturing a warm-up deliberately,
which this file previously said was the only thing that would settle it.
`analysis/captures/2026-10-05-display-bus-warmup.sr`:

    0.040s [ 46]   ...one degree at a time...   52.489s [ 87]
                                                54.631s [ 88]
                                                57.165s [ 95]   <- jumps

The boiler climbs **one degree at a time from 46 to 88, then jumps straight
to 95 with no 89–94** — 48 change-events across 2270 digit frames.

**The ±1 °C jitter elsewhere in the same ramp makes the skip more striking,
not less**: the display demonstrably flickers between adjacent values at
47/48 and 54/55, so 89–94 is not a display that cannot show those numbers. That is exactly the pattern in `-95c-poweron.sr`.

So of the three stories told about it, the third — "the boiler genuinely
passing 88 °C" — was right, and the objection that killed it was the error:
"no 89–94 in between is not how a warming boiler reads" assumed a behaviour
this machine does not have. **It really does skip 89–94.** Why is still
unknown; the display may switch from reporting the boiler to reporting the
setpoint once it decides it is ready.

**The ` 95` at +4.7 s in `-cold-boot.sr` is explained the same way**: that
machine was already hot. No boiler reaches 95 °C in 4.7 s, and that
discrepancy sat unremarked in this file.

**Idle: the display shows a temperature in °C — but WHICH temperature
depends on the range, and the range that matters is the ambiguous one.**

**Below ~88 °C it is demonstrably the actual boiler**: during a warm-up it
climbs one degree at a time and **jitters ±1 °C** (` 47`→` 48`→` 47`→` 48`
at 1.9–2.0 s; ` 54`→` 55`→` 54`→` 55` at 8.5 s), which is what a live
readout looks like.

**At ` 95` it is indistinguishable from the setpoint.** In the same capture
it sits at ` 95` for **1134 consecutive frames — 57 s without a single
change**. A PID-controlled boiler does not hold ±0 °C for a minute. And
during the post-steam cooldown the display blinks ` 95` while the boiler is
demonstrably hotter than that.

**This matters for `boiler_temp_start_dc`** (spool v2, migration 008),
which is sampled immediately before a shot — i.e. always in the ambiguous
range. An earlier draft of this paragraph claimed the warm-up "confirmed"
the column measures the real boiler and so rescued 008's rationale. **It
does not**: it confirms the behaviour only in the range the column is never
sampled in.

What the column *does* reliably carry: a steady ` 95` means at setpoint; a
blink or a different value means not. That is still worth storing — **except
for a shot pulled during steam, for seconds after it, or after a setpoint
change, where it is unreliable on any firmware**: steam's steady `165`
decodes as TEMPERATURE for as long as steam holds temperature (minutes,
live), and the first cooldown blink cycles and held-button ramps for
seconds; 0.9.9's invalidation at the next blink frame only shortens that.
A single-frame misread can also be stored (CLAUDE.md). Exact windows are not stated, for the reason CLAUDE.md gives.
*(Until 2026-11-13 this said a 0.9.9 cooldown shot records no boiler
temperature and that the old decoder's post-steam ` 95` was "not seen in the
steam capture"; it is, 9 frames.)* Settling
whether it is ever a true boiler reading above 88 °C needs a capture with
the boiler deliberately pulled off setpoint and allowed to recover. During a brew the
machine takes the display over for a **shot timer in tenths of a second**
(counts `001`→`169` across 16.8915 s — 168 steps, i.e. 16.8 s of
displayed time; see the agreement table below, and do **not** restate it
as "a 16.9 s pull", which compares against the final value instead of the
interval), so temperature is *not* readable
mid-shot. That timer is a gift, but a narrower one than first recorded. It IS the
machine's own pump-on to pump-off measurement — stopping a cycle by hand
stops the timer, so it tracks real pump time rather than counting out a
stored duration (verified 2026-10-03: a 2Cup cycle cut short by hand
stopped at `210`).

**It does NOT tell you which switch direction ran.** 1Cup and 2Cup each
produce exactly one 67-bit payload and it is byte-identical between them;
nothing on J5 distinguishes a clean cycle from a shot. So the display
replaces 0c for *timing* only. Deciding what kind of event it was still
needs J2.

Agreement with real time, from the first frame showing `001` to the first
showing the final value. (**`000` IS displayed** — once per brew, always
as a standalone 66-bit frame, which is why a decoder that only understood
merged frames never saw it. Firmware 0.8.0 does.)

| | displayed steps | measured | error |
|---|---|---|---|
| 2Cup `001`→`210` | 20.9 s | 21.0061 s | **+106 ms** |
| 1Cup `001`→`105` | 10.4 s | 10.4303 s | **+30 ms** |

Both are of the order of the display's own 100 ms tick plus the ~41 ms
frame period, so there is nothing to explain — but **do not quote this as
"within 100 ms"**, because 106 ms is not. Two earlier claims here were
wrong: "6 ms" compared against the final displayed value instead of the
interval, and "within the display's own 100 ms quantisation" was asserted
without checking that 106 > 100.

## What the firmware stores as the shot timer (0.16.1, 2026-11-25)

`MachineContextTracker` (`firmware/src/machine_context.h`) turns the TIMER
frames into a shot's `machine_timer_dl`. Up to 0.16.0 it carried the
running maximum into every pour and read it at completion, so a hot-water
draw stored the previous brew's timer and a flush pressed while SETTLING
replaced the shot's. 0.16.1 replaced that over thirteen review rounds; what
stands:

- **The display holds the final value ~5 s after pump-off** (2026-10-03
  captures: `105` from 12.07 s to 17.22 s, `210` from 24.33 s to 29.45 s,
  then TEMPERATURE ` 95` 41-75 ms later). Each value shows on 2-3 frames
  (41 ms frames, 100 ms ticks).
- **A run is its date**: frame time minus reading. A frame counts only when
  the frame before it was TIMER with the same date within 0.3 s, so a
  misread seconds digit never counts. Within one run the date jitters
  ≤ 66 ms frame to frame and drifts 112-175 ms over 10-21 s (the display
  clock is ~0.5 % off), absorbed because the run's date follows each
  rising frame.
- **A rise needs both frames of the pair** (the run reaches the lower
  reading), so one misread frame never raises it, **and a run advances no
  faster than time passes unseen**: two ticks plus one per 100 ms since a
  frame last showed its value or less. In view and counting, or once a
  hold is confirmed, that is 2-3 (a few more in the ~0.5 s before a hold
  is confirmed: +5 at most, measured), so a misread dated to match the run cannot raise it
  by seconds; after a dropout or a `loop()` stall it grows with the gap.
  The held value after a blind spot goes only into the pour that run
  belongs to: one already holding it, or one whose first drip (the
  detector's backdated t=0) came while the run was still going -- a brew
  confirmed late inside a stall -- never a hot-water draw that dripped
  after pump-off.
- **After a blind spot at pump-off the held final value is the run's**,
  when it is within that allowance and only TIMER frames came between, so
  the hold is recognised from there.
- **A frame showing the run's maximum (or up to five tenths below it, if a
  misread raised it early in the hold) keeps the run** without moving its
  date, and once 0.5 s has passed since the run last rose -- longer than a
  2-3 frame misread, which can also land on the run's value with its date
  walked -- **the run has stopped and nothing raises it again**: a run
  never resumes, a restart has a new date. **Another date is a candidate
  until it counts up TWICE**: a real restart, flush or brew does within
  ~0.3 s; a misread pair rises once and falls back, so a misread that
  repeats -- two idle `" 95"` frames, or a tenths misread on a held value
  the tracker did not recognise as the hold -- never becomes a run.
- **Pour start carries the run only if it counted up within 0.5 s**;
  `onPourStop()` takes the newest run of the pour that began at or before
  the detector's backdated stop, and only that run may keep counting. A
  run unseen for 30 s is retired on the next frame of another kind.

**Known limits:** a flush pressed after pump-off but before the scale's
stop is stored as the shot's, at its full length -- above or below the
shot's own; a pour with no timer of
its own confirmed within 0.5 s of another run's last count carries it;
eight or more new runs between the stop and its freeze lose the shot's run
(0); the stop time is the scale's BLE arrival, ~100-200 ms late. **Own-run
precision, short or a few tenths high, never another run's:** a blind
spot spanning pump-off is made up from the held value when the tracker sees
the hold afterwards, but not when the blind spot outlasts the ~5 s hold or
a non-TIMER frame comes between -- then everything after the last rise seen
is lost (seconds for a multi-second stall); a steady `loop()` period of
~300 ms or more never pairs two frames within 0.3 s and misses the final
value; and the same misread on two frames in a row in the run's last rises
or before the hold is confirmed (~0.5 s after the last rise) raises it by
up to ~0.5 s in clean view, up to ~0.9 s on the first frames after a
blind spot at pump-off (a draw confirmed within 0.5 s of that carries it);
after such a blind spot a raise of more than five tenths leaves the hold
unrecognised, so a second, date-matched misread can raise the shot by
seconds and reach a draw in the hold (replayed with injected misreads:
26.0 s for 21.0 s; two misreads, rare); and
with a slow `loop()` (~150 ms, one frame per tick) a misread pair late in
the run that repeats the value already reached can mark it held while the
pump still runs, freezing it short (replayed with an injected misread on
the 2026-09-28 capture at a 150 ms loop: 15.6 s for 16.9 s; rare). Review 8 tried a rise cap for both; it
locked runs out after multi-second stalls and let idle glitches in, and was
reverted (review 9, 2026-11-25). With the
machine off the bus is silent and nothing retires a run, so an off period
ending within 30 s of a multiple of 71.6 min (the `micros()` wrap) could
make an old run look recent; carrying it would also need a pour within
0.5 s of that wrap -- negligible.

**Tested against the real captures** (review harness, all 12 display-bus
captures, 2026-11-25): normal shots, stops at and before pump-off, the
scale going flat while the pump runs, pours inside and after the hold, and
the steam, button, setup-menu and boot captures as negative controls (no
run, 0 stored) all came out as the glass shows; about 6,300 single-frame
misread injections never raised a stored value; spliced back-to-back runs
only reproduced the pre-stop-flush exception. Host tests: cases 16-49 in
`firmware/test/host/machine_context_test.cpp`.

