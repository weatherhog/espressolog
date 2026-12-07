# Shopping list

Supersedes the parts tables in `docs/phase-0-plan.md`, which were written
before the connectors were identified and before the multimeter broke.

Everything here is **Phase 0: read-only** in what it can *do*. Hard
invariant 1, as amended 2026-10-12, turns on whether a signal can be driven,
not on what is soldered to the board.

**That changes this list.** The 2026-10-08 build decision populates and
bench-tests the actuation parts **now**, behind open jumpers, rather than
leaving footprints. So the §"Deliberately not yet" block at the bottom is
**no longer deliberate-not-yet** — those parts move into the Phase 0 order,
at **8 × photoMOS (4 in service, 4 spare) and 3 × 2-pin header**, decided
2026-10-12 *(the header count is superseded: 4 per board since the selftest
header, §7)*, with the LED drive costed in §7 for the first time.

---

## 1. Order status — don't buy twice

### The PCB — ORDERED 2026-11-25, RECEIVED 2026-12-05, and it supersedes the perfboard

**One PCB replaces the hand-wired perfboard** (sense and drive, devkit
socketed, the T-pieces replaced by on-board IN/OUT pass-through headers, J3
NTC tap reserved and unfitted). Designed in `hardware/pcb/`, merged as
PR #34 (`d68446d`). **Ordered at JLCPCB on 2026-11-25: 5 bare boards**,
2 layers, 1.6 mm FR-4, 1 oz, HASL leaded, EuroPacket DDP; the operator
solders them. Assembly was checked and dropped: every one of the 26 lines
in JLC's quote was "Extended" with no stock, ~$78 in loading fees alone
(JLC's line count, from the operator's download, not the repo CSV's). **Received 2026-12-05, none built yet.**
*("Not yet received" until then.)*

**The perfboard's drive side stops at its three DIP-16 sockets**
(soldered 2026-11-24). The perfboard stays on the machine, logging, until
the PCB passes its bench test (`hardware/pcb/README.md`, "Before first fit:
meter it").

**The board's BOM is a shopping list for anything short:
`hardware/pcb/fab/espressolog-board-bom.csv`** (reference, value, footprint,
DNP, quantity; the copy with LCSC numbers is the operator's JLC download and
is not in the repo). *(This said "it is not in the repo" until 2026-12-06;
it is, in `fab/`.)* **It lists only schematic parts**: the DIP-16
×3 and DIP-8 ×4 sockets, jumper shunts, OUT cables and the devkit itself
are not in it. The devkit's two 1×22 female headers are (J11, J12).
*(This said they were not, as did `hardware/pcb/README.md`, until
2026-12-06.)* The DIP-8 sockets
go on **whole** — the PCB has a footprint for the unused half — so the
`DIL08PZ` no longer have to be cut, which never worked.

**The PCB needs a full second set of parts.** The perfboard stays in
service until the PCB takes over, so every value it holds is held twice.
**Count the drawer against the BOM's fitted rows before soldering**:
8.2 K ×10, 100 K ×5, 150 K ×4, 220 K ×5, 10 K ×7, 330 K ×4, 470 K ×1,
1 K ×4 (the readback value is still OPEN; 1 K is the proposal), 330 Ω ×4,
1 µF MKT ×5, 100 nF ×3, BC547B ×4, `CD74HC221E` ×2 (U3 stays out),
AQY212EH ×4, 2-pin headers ×4 (JP1–JP4), test loops ×2 (TP1, TP2), the XH
headers for J2/J4/J5 IN (`S5B`/`S3B`/`S4B`-XH-A, side-entry) and OUT
(`B5B`/`B3B`/`B4B`-XH-A, vertical), the devkit's 1×22 female headers ×2
(J11, J12) — plus the DIP sockets above, which the BOM leaves out. J3 and
J23 are fitted rows in the BOM and are left out here on purpose: they are
needed only for the J3 measuring run (*Outstanding — for the PCB*). What is
not recorded is how many of each are left after the perfboard build; the
purchase counts are in *Received* below. Of the 25 8.2 K held before the
build, the perfboard took 10 and the analyser taps 4 (0b ×3, J4 ×1), which
leaves ~11 against the 10 needed: count them. *(Until 2026-12-06
this named only "220 K ×5 and 150 K ×4" as possibly short.)*

**THE PERFBOARD ORDER CLOSED 2026-10-28, and what it bought has arrived;
what is still to buy is for the PCB, under *Outstanding — for the PCB*
below.** *(Until 2026-12-06: "THE ORDER IS ESSENTIALLY CLOSED AS OF
2026-10-28 — one item outstanding (the second balance-lead pack), and
several still in transit." The pack was withdrawn on 2026-11-26.)*

**This line said "CLOSED… Nothing is outstanding" when the restructure
landed, and that was the restructure's own first defect.** A status column
is only as good as the audit behind it, and this one was written by
sorting the old list rather than by checking it: it inherited a wire
nobody owned (below), it dropped a priced §5 row, and it declared an order
closed that gained two more items the same day.

**This section used to be a list headed "Already ordered" with no status
column, and that is the defect this restructure fixes.** Asked on
2026-10-28 what was still missing, nobody could answer it from this file:
it recorded deliberation, carried nothing about the Mouser, Reichelt or
AliExpress orders, and the perfboard and the board wire had both fallen out
of the ordering entirely because the decisions behind them were settled in
conversation and never written down. **A BOM without a status column is not
a BOM.** Keep the three states below.

### Received

| Item | For |
|---|---|
| **Mixed JST-XH balance extension pack, 2S/3S/4S/5S/6S** (GTIWUNG, €6.99) | the T-pieces — covers J4 (2S), **J5 (3S)**, J2 (4S) |
| JST XH connectors (`XHP-4/5/3`, `SXH-001T-P0.6`, `B*B-XH-A`) | now optional, see §2 |
| **26 AWG silicone, 0.13 mm², 6 colours, 6 m each** | the three T-piece branch wires. **Bought 2026-10-28 — and this row claimed it was already owned from `0ac006c` onward. It was not. See below.** |
| **24 AWG solid core, 7 colours, 7 × 9 m** (Haerkn, €16.98) | **all board point-to-point — see §5** |
| 8.2 K, 15 K, 100 K, 150 K, 220 K, 1 K resistors | every divider; complete since 2026-10-08 |
| **Female header strips, 40-pin single-row, ×10** (CHANZON, €4.59) | devkit sockets — wanted 5, over-covered |
| **XH board headers, SIDE-ENTRY (90°), 3/4/5-pin, ×10 each** (€6.54) | one per harness — wanted ×5 each, over-covered. **Right-angle, the `S`-series equivalent — see §5** |
| **Round-hole DIP-16 sockets ×10** (IBUW, €2.19) | the `CD74HC221E` |
| Multimeter | replacing the broken one |
| Pinecil V2 + BC2/D24 tips | §6 |
| **Crimp set** — ratcheting tool, 0.08–1 mm², 550 JST-XH housings, 800 XH pins | the T-piece and OUT-cable plugs. **In hand, confirmed 2026-11-26** *(listed as in transit until then)* |
| **XH board headers, VERTICAL, 3/4/5-pin** | the PCB's OUT headers J24, J25, J22. **In hand, confirmed 2026-11-26** |
| Cable gland, cable ties | operator already had them |
| M3 screws + standoffs | operator already had them — never costed here, and it never needed to be |

**THE 26 AWG ROW WAS FALSE FOR THE WHOLE LIFE OF THIS FILE, AND THE STATUS
RESTRUCTURE ENTRENCHED IT RATHER THAN CATCHING IT.** *"Silicone hookup
wire, 26 AWG | all harnesses"* entered at `0ac006c`, the commit that
created this document, under the heading **"Already ordered — don't buy
twice"**. No 26 AWG was ever owned. On 2026-10-28 the restructure carried
it into an explicit **Received** state and narrowed its purpose to
"harness branch wires" — promoting an unchecked claim to a stronger one,
which is the opposite of what adding a status column was for. Confirmed
with the operator 2026-10-28; the wire named above was bought that day.

**This is now two wires with two jobs, and they are not interchangeable.**
**24 AWG solid core** for board point-to-point (§5) — solid, so it holds a
dressed route and seats in a perfboard hole. **26 AWG silicone, stranded**
for the T-piece branches — flexible and 200 °C, which is what a wire
leaving the inside of the machine needs. Neither substitutes for the
other: solid core work-hardens and snaps under vibration, and stranded
silicone will not stand up in a perfboard.

**CLOSED 2026-10-29 — THE TEST T-PIECES ARE 22 AWG, and the build set
will be made fresh** (the bench J4 one may go back in for 0d — below).
*(The heading said "and they are being rebuilt" until 2026-11-06.)*
Operator: the three T-pieces used for every bench session so far were made with 22 AWG, not the 26 AWG `docs/phase-0-status.md` records, and
**the build T-pieces will be made fresh** from the 26 AWG silicone bought
2026-10-28. So the as-built record was wrong by four gauges *(which went
on "in the safe direction — 22 is thicker than 26, so the chafe-to-ground
concern below never applied to them" until 2026-11-05)*, and the build's
wire will be the specified one *("the wire going into the machine will be
the specified one" until 2026-11-06)*. For the build
the series-resistor protection was given up — J2's on 2026-11-03, J4's
and J5's on 2026-11-05 — and **the chafe risk is accepted, not answered
by the wire**: with raw lines in the cable a chafe is now a hard short,
and silicone insulation has poor abrasion resistance, so sleeving at the
gland is worth considering. The 2026-10-18 series-resistance check stands for the test
articles; it says nothing about T-pieces not yet built. *(22 AWG is the top
of `SXH-001T-P0.6`'s AWG 28–22 range; the rebuild's 26 AWG sits inside it.)*

The question as it stood for a day, kept because the reasoning is right
even though the answer arrived from the operator and not from a caliper:

**WHAT GAUGE ARE THE BUILT T-PIECES? And it is cheap to settle,
because THEY ARE NOT IN THE MACHINE.** `docs/phase-0-status.md` describes
the J5 tap as *"3 × 26 AWG silicone"* (its layout diagram) and the branch
as `[J5 conductor] - [8.2K] - [26 AWG out]`. All three were built
2026-10-03, exist, and carry their series resistors — metered 2026-10-18,
female-to-male-end on each branch. **But if no 26 AWG existed until
2026-10-28, that gauge is a specification that was never met, not an
as-built record, and the wire actually in them is unrecorded.** The
2026-10-18 check measured *resistance*, not gauge, so it does not settle
this.

**This paragraph said "hardware already INSIDE the machine" and "measure it
next time the case is open" until 2026-10-29, and both were wrong** — the
operator confirms no T-pieces are fitted at present. They are on the bench,
so this is a caliper or a strip-and-look away, today, with nothing to
disassemble and no machine to open. **The chafe-to-ground argument that
made it sound urgent applies to where they are GOING, not where they are**.
*(That sentence went on "it is a reason to settle the gauge before they go
back in, not a reason to open a machine. Thinner than specified is still
the direction that matters" until 2026-11-05.)* The gauge question is
answered (22 AWG, CLOSED above). **The bench J4 T-piece may go back in for
the 0d experiments, with the bench breadboard only — never the build
board**, whose own 100 K would sit in series with the T-piece's and pull
the GPIO6 divider junction below VIH (~2.40 V against 2.475 V). Check
its insulation first. *(A draft of 2026-11-06 said these test articles
were not going back at all.)*

*(`docs/phase-0-status.md` does say "all three T-pieces in the machine" —
that is inside its dated **2026-10-08 bench session** heading, a record of
that session rather than a live-state claim, so it is not a stale fact.
Its J4 entry already says that tap is unplugged.)*

### Ordered — received, except as noted

*(Headed "Ordered, in transit" until 2026-12-06.)*

**Reichelt, €42.28, 2026-10-27 — RECEIVED by 2026-11-03**, when its '221, 330 K and 1 µF MKT were on the bench. `CD74HC221E` ×10 · BC547B ×14 · 330 Ω ×25
· **330 K ×10 and 470 K ×10** · MKT 470 nF / 680 nF / 1 µF ×10 each ·
470 pF NP0 ×10 · 100 nF X7R ×10 · `DIL08PZ` ×10 · `DIL16PZ` ×10 ·
`WSL040G` male header · adhesive 3:1 heat-shrink 4.8 mm and 6.0 mm, 1 m each.

**AliExpress.** AQY212EH DIP-4 ×10. **Arrival not recorded here** — count them before the drive bench test.

**`DIL16PZ` ×10 DUPLICATES the round-hole DIP-16 sockets ×10 already
received.** Both are precision 16-pin DIP sockets and the build needs
**two**, for the `CD74HC221E` *(three until 2026-10-29, when the channel count
was decided — see §7)*. That is twenty sockets against two — no
harm done and nothing to return at this price, but it is exactly the
"don't buy twice" failure this section's status column was added to
prevent, and it got through on the same day the column was added. **§7's
DIP-16 socket row is satisfied twice over: treat it as €0.** By the
same token `DIL08PZ` ×10 yields twenty DIP-4 halves against
the **four** DIP-4 sockets needed — that one is deliberate, and §7 says
why. *("the **eight** needed" until 2026-10-30; see §7's socket row.)*
<!-- fact:dip4-sockets four DIP-4 -->

**Crimp set, ordered 2026-10-28 — RECEIVED, see *Received*.** Ratcheting
crimp tool, **0.08–1 mm² (AWG 28–18)**, with **550 JST-XH housings and 800
XH pins**.

**Amazon.** **Perfboard 10 × 10 cm, FR-4, 1.6 mm, 1295 holes, ×5** — ordered
2026-10-28, **RECEIVED by 2026-11-03, and the delivered board is 35 × 38 =
1330, not 1295** (counted that day: A–Z then A–L along one axis, 35 along
the other) *("NOT RECEIVED as of 2026-10-29" until then)* ; supersedes 7 × 9, see §5. *(Until 2026-11-03 this added "the Received
table at the top of this section does not list it and should not"; it stays
under this heading only so the order record is in one place.)* *("the Received table below" for part of that day; it is above.)* *(This line said
"in hand by 2026-10-29, when the grid was counted" for part of that day. The
grid was counted on the listing's product photo, not on a board.)* **Listing, verbatim (operator,
2026-10-29):** *"Material: hochwertige Glasfaser FR4 · dicke: ca. 1,6mm ·
Lochabstand: 2,54 mm · Lochdurchmesser: 1 mm · 10x10cm / 3,94 x 3,94 Zoll ·
Anzahl Löcher: 10 x 10 CM mit 1295 Löchern"*. **It states the count and not
the grid**, and the count is **wrong for the delivered board** (see above).
*(Superseded 2026-11-03 — kept as the record of the photo count:)* the grid
was **counted off the product photo, 2026-10-29: 35 × 37**, which is the vendor's 1295 to the hole, so the 36 × 36 reading
that "3,94 × 3,94" leaned on is dead — it would need the stated count and
the photographed grid both wrong. **PHOTO-COUNTED, not counted in hand**: a
listing photo can be a stock image shared across sizes, and the agreement
with 1295 is what made this one credible for this size. The delivered board
was counted on 2026-11-03 and differs. *(Read "exactly as open as §5 says" until the photo count, the
same day.)*

**`100 nF X7R ×10` is the one ordered line here with no row and no recorded
purpose** — presumably supply decoupling for the '221 and the photoMOS
block, which is good practice and is not written down anywhere in this repo.
Give it a §7 row with a stated purpose, or drop it from the build. Flagged
2026-10-29; everything else on these orders traces to a row.

**The RC pair is the point of the 330 K / 470 K order**, and it is not
obvious from the line item: against the three MKT values it gives a
six-point sweep for the one-shot. `t_W = 0.7·R·C`, as predicted before the
bench:

| | 470 nF | 680 nF | 1 µF |
|---|---|---|---|
| **330 kΩ** | **109 ms** | 157 ms | 231 ms |
| **470 kΩ** | 155 ms | 224 ms | 329 ms |

All six are far below the ~2 s reprogram threshold. **109 ms may be too
short** — the latching minimum is bounded only at "under ~140 ms", true
value in [23, 137] ms — which is exactly why a sweep was bought rather than
a pair. `t_W = 0.7·R·C` is characterised at 4.5 V and this runs at 3.3 V,
so the widths above are predictions, not values to build to. **Two pairs have
since been measured at 3.3 V (2026-11-03): 330 K / 1 µF gives 220 ms and is
the drive pair chosen; 470 K / 1 µF gives 315 ms and is the PROPOSED gate's
candidate.** The other four were not measured.

### Outstanding — for the PCB, 2026-11-26

| Item | For |
|---|---|
| **XH 2-pin, side-entry `S2B-XH-A` ×1 and vertical `B2B-XH-A` ×1** | J3 IN and OUT, the PID sensor pass-through — needed only for the J3 measuring run; the NTC plug stays on the machine's own J3 until then, so the board can be built and run without them |
| **`XHP-2` housings, a few** | the J3 OUT cable — only if the crimp set has no 2-pin housings (unchecked) |
| **2.54 mm jumper shunts ×3, closed-top, with a pull tab** (decided 2026-12-06) | **bench only, all three kept outside the box**: one for **JP3** (LED supply) in the drive bench test, **taken off before the board goes back on the machine** (decided 2026-12-06, `docs/drive-bench.md` step 6); one for JP4 in `selftest`, with the J24 OUT cable off the machine; one spare. **JP1–JP4 all stay open on the machine through Phase 0.** JP1/JP2 are never fitted before Phase 1 (`docs/drive-bench.md`, "Stop there"). JP3 open is what keeps a bridge at R7.1–R40.2 (`hardware/pcb/README.md`, bridge-prone pads) from putting 3V3 on the Steam line past the (a) jumpers, and Phase 0 never lights the LEDs. *(A draft on 2026-12-06 said JP3 stays fitted after the bench test; reversed the same day: the R7.1–R40.2 bridge, listed in the README since 2026-11-24, actuates Steam with JP3 fitted.)* |
| **Nylon M3 standoff, screw and wide washer** | mounting hole H2, top right, ~2 mm from the pos 1 jumper pin — nothing conductive at that corner (`hardware/pcb/README.md`) |

**Not to buy yet: the J3 NTC tap parts** — the table in
`hardware/pcb/README.md`, "The J3 NTC tap", is the list (U8, R60–R68,
C20–C22, with fit-one choices among them).
They wait for the J3 readings `hardware/pcb/README.md` asks for, and the tap
stays unfitted until then.

**Still to make, not buy: the OUT cables** — 3, 4 and 5-pin now (J24,
J25, J22), the 2-pin J23 only for the J3 measuring run; straight through
pin 1 to pin 1, 26 AWG silicone, metered — with the crimp set, decided
2026-12-06. *(`hardware/pcb/README.md` described ready-made cables until
then.)*

*(Until 2026-11-26 this section said "The second mixed balance-lead pack
(~€7), and nothing else." Withdrawn: the build T-pieces were made with the
crimp set and soldered headers (decided 2026-11-05), and the PCB replaces
the T-pieces with on-board pass-throughs, so no balance lead is needed.)*

**This section said "Nothing" on 2026-10-28 and was wrong twice over.** It
missed the balance-lead pack, which was a priced §5 row the whole time;
and it named the pre-crimped kit as "the only open question" in the same
breath as the crimp set being ordered, which closes that question from the
other direction.

### What the crimp set does and does not settle

**Settled: the crimp problem.** §2 was written around *avoiding* it — the
`SXH-001T-P0.6` is an open-barrel contact that pliers cannot seat, so the
plan was balance leads end to end and a pre-crimped kit only if the tap
ends had to be detachable. A ratcheting tool plus 550 housings and 800
pins retires that whole branch: **the `XHP`/`SXH` parts already in
*Received* become usable, and the pre-crimped kit is off the list for
good** rather than "optional". Detachable tap ends — §2's one reason to
want the kit — are now the cheap option, not the expensive one.

**Range checks out, and the contact is the limit, not the tool.** The tool
spans 0.08–1 mm² (AWG 28–18); `SXH-001T-P0.6` spans **AWG 28–22
(0.08–0.33 mm²)**. The 26 AWG silicone at **0.13 mm²** sits inside both.
The tool's AWG 18 end is unusable with XH contacts, so do not size wire
from the tool's label.

**NOT settled, and moot since the PCB: the male cable end.** *(Until
2026-12-06: "…, so the balance leads stay". The PCB's on-board
pass-throughs need no male cable end, so no balance lead is needed;
withdrawn 2026-11-26, see "Outstanding — for the PCB" above.)* This is
the inference to not make. **XH is a wire-to-board series — there is no
cable-mount male housing at all** (§2, "The male end of the T"), and no
crimp tool creates one. 550 XH housings are the **female** side; if the
kit also ships `B*B-XH-A` board headers they duplicate the side-entry set
already in *Received* and still give no male cable end. **Verify what
actually arrives by mating it, not by reading the listing** — this file
has now been caught by a listing twice (the "JST EH" spec row, and the
"XH 2.54mm Vertical" headers in §5).

**One of each, not five of each — so there is exactly one 3S.** The J5
T-piece is a strip-a-window-and-solder job, and if it goes wrong there is
no second 4-pin lead in the bag.

**The 5S and 6S are both practice pieces.** Nothing on this machine is 6-
or 7-pin. An earlier version made the 6S the shared cable-to-box connector;
that is **superseded** — the box now takes **one keyed connector per
harness** (J5 4-pin, J2 5-pin, J4 3-pin), keyed by pin count — a larger
plug cannot enter a smaller header; a smaller plug forced offset into a
larger one is untested (§3) *("cannot be cross-plugged" until
2026-11-05)* — and which the 6S's seven conductors could not
have carried anyway against the ten now needed. See
`docs/phase-0-status.md`. Practise the strip-and-solder on the 5S and 6S;
only then touch the 3S.

**Wire is 22 AWG silicone** (confirmed in the listing spec), so there is
no PVC-to-silicone transition to engineer — the lead itself is rated for
the environment. The branch wires still solder onto it, in 26 AWG
silicone, but that is one joint in one material rather than a splice
between two.

**That listing calls the connector "JST EH" in its spec table while its own
title says "JST-XH". The spec row was boilerplate error — **confirmed XH
on arrival, 2026-10-01.** The product is defined by what it mates, and
hobby LiPo balance ports are XH in all but a few outliers. Recorded
because XH/EH is the exact pair this project already lost two
evenings to: same pitch, same pin span, same width to 0.3 mm.

**Seat it before soldering.** This is what turns the paragraph above into
a fact, and it is the last check before the part is modified. Machine off
and unplugged:

1. Does the lead's **male** end seat and latch in J5 on the board?
2. Does the machine's **own harness plug** seat and latch in the lead's
   **female** end?

Both must work, because the T sits between them. If either will not seat,
stop rather than force — an EH in an XH shroud feels wrong before it feels
stuck. Depth (5.7 mm XH vs 3.8 mm EH) is the fallback if you want to know
before trying.

---

## 2. The crimp problem, and why it no longer applies

Kept because it is the trap anyone rebuilding this would walk into, and
because the fallback route still needs it.

**JST XH crimp contacts need a crimp tool.** `SXH-001T-P0.6` is a tiny
open-barrel contact with two separate crimp wings — wire and insulation —
and pliers do not produce a contact that seats in the housing. This is
what would have stalled the build.

**The balance leads sidestep it entirely** — they arrive terminated at
both ends, so nothing needs crimping. The route below is only relevant if
a lead turns out not to mate, or if you want the tap ends themselves
connectorised.

**Pre-crimped housing kit.** Multi-pin XH kits sold for LiPo balance leads
(2–10 pin housings, ~90 pre-crimped wires, tweezers, no tool required —
you push the contact into the housing) cost about €10. Look for one whose
wire is **silicone**, not PVC: 22 AWG silicone is the top of the
`SXH-001T-P0.6` range (AWG 28–22) and ~200 °C.

Two things to check on any such listing:

- **"XH 2,54 mm" is the usual misnomer** — XH is 2.5 mm. A listing that
  mentions LiPo balance leads is very likely the right part whatever the
  title says, because balance connectors are nearly always XH — but the
  male ends on
  those leads are aftermarket clones rather than genuine JST, so fit is
  worth checking rather than assuming. Anything genuinely specified as
  Molex/Dupont 2.54 is not equivalent and will not mate.
- **The kit is the female side only.** XH has no cable-mount male part at
  all; see the balance-lead note below.

A crimper (Engineer PA-09, IWISS SN-01BM; €25–40) is then optional, and
only worth it if you expect to keep making harnesses. SN-28B is the cheap
one and is mediocre on XH.

**SUPERSEDED 2026-10-28: a ratcheting crimp set was bought** — 0.08–1 mm²
(AWG 28–18), 550 XH housings, 800 pins. So the pre-crimped kit above is
**not** being bought, and the reasoning in this section inverts: crimping
is no longer the thing to design around, it is available. The
`SXH-001T-P0.6` contacts already in *Received* are usable.

**Three things that survive the change.** The contact range still binds
before the tool's does — AWG 28–22, so **do not size wire from the tool's
AWG 18 label**. The *"XH 2,54 mm is the usual misnomer"* warning still
applies to the 550 housings, and they are unverified until mated. And
**"the kit is the female side only" is still true of this set too** —
read the next section before assuming the balance leads can be dropped.

### The male end of the T: balance extension leads

**XH is a wire-to-board series only.** The catalogue has `B*B-XH-A` (top
entry) and `S*B-XH-A` (side entry), both through-hole PCB parts, plus
`XHP-*` housings for the cable side. There is **no cable-mount male
housing**, so a male XH cable end cannot be built from genuine JST parts.
A pre-crimped kit therefore gives you the female half only, and an in-line
T needs both:

```
board J5 (B4B-XH-A) <-[XHP-4]- your T -[male XH]-> machine's harness plug
                                   |
                                   +-- taps out to the ESP32
```

The RC world solved this: **LiPo balance extension leads** are male-XH to
female-XH on cable, wired 1:1 — precisely the pass-through half of the T,
pre-made, often in 22 AWG silicone. A balance connector for an *n*S pack
has *n*+1 pins, which maps onto this machine exactly:

| Connector | Pins | Buy | Milestone |
|---|---|---|---|
| **J5 display** | 4 | **3S** balance extension | **0e — critical path** |
| J2 `BOTONE` switches | 5 | **4S** balance extension | 0c |
| J4 flowmeter | 3 | **2S** balance extension | 0d |

**Count the pins, not the S.** The cell count is one less than the pin
count, so the obvious-looking 2S is a 3-pin and will not fit J5. The mixed
2S–6S pack beats singles — all three connectors for about €7, and the
5S/6S are practice pieces. (Bought; see section 1.)

Build: plug in line, strip a window mid-cable, solder branch wires to the
conductors you want, adhesive-lined heat-shrink over it. Unplugging
returns the machine to stock.

*(The next two paragraphs describe the balance-lead build, superseded
2026-11-05 by "The build T-pieces" below. So is their resistors-at-the-source
rule: from 2026-11-05 every series leg is on the board.)* Note the window is **not** empty: the two 8.2 kΩ series resistors live in
it, soldered inline, because series resistance has to be at the source to
protect the machine from a fault further down the cable (reasoning in
`docs/phase-0-status.md`). So allow for two resistor bodies, generous
heat-shrink over them, and a cable tie for strain relief — this is the
one part of the build that is inside the machine and not reworkable.

**This makes the pre-crimped kit optional.** Nothing in that build needs a
housing or a contact. Buy the kit only to make the tap ends themselves
detachable, or as spares — otherwise a balance extension, solder and
heat-shrink is the entire T-piece.

**2026-10-28: the kit is not being bought, and detachable tap ends got
cheap instead.** The crimp set above supplies housings, pins and a tool,
so the "only to make the tap ends detachable" case is now the default
option rather than a €10 decision. **What it does not change is this
section's conclusion**: the male cable end still does not exist as a JST
part, so **every T-piece still starts life as a balance extension lead**,
and the second pack in §5 is still the insurance against ruining one.
*(Superseded 2026-11-05: the build T-pieces use a soldered `B*B-XH-A` as
the male end instead — see "The build T-pieces" below. The pin-by-pin
check below applies to that build as well as to any balance lead.)*

**Verify continuity pin-by-pin before it touches the board.** Some balance
extensions are deliberately wired **mirrored** for particular adapters, and
this cannot be established from a product photo — the wires twist freely
and the colours are the manufacturer's choice, not a standard. First job
for the new multimeter:

1. Lay the lead flat on the bench with **both latches facing up**. Do not
   turn either end over — "looking into the mating face" flips left and
   right, which is how a correct lead reads as mirrored and a mirrored one
   passes. Pin 1 is then the same side of both housings; call it the left.
2. Meter on continuity. Left-most of one end → left-most of the other:
   must beep.
3. That same pin against the other end's remaining three: must **not** beep.
4. Repeat for each position. You want a 1:1 map and nothing else.

Any cross means a mirrored lead. In line at J5 that lands the board's
ground on `Disp-P4` — the bidirectional line, and the one connection on
that connector that can actuate the machine. Four beeps rules it out.

**Colour is not evidence on this machine.** The J5 harness is
red/black/red/black because it was cut from two 2-wire reels, and **ground
lands on a red one**. This already cost an evening once.

**Fallbacks** if the extensions cannot be sourced: solder directly to a
`B4B-XH-A`'s pins and encase the back in adhesive-lined heat-shrink (the
joints then take all the strain), or mount the header on a scrap of
perfboard (robust, but a rigid lump).

**Do not substitute 2.54 mm Dupont male pins.** They insert — 0.12 mm of
accumulated error across four pins — but the `XHP-4` latch has nothing to
grab, and this machine has a vibratory pump.

### The build T-pieces: crimped plug plus soldered header — DECIDED 2026-11-05

**The balance leads are no longer the plan for the build T-pieces.** With
the crimp set, the 26 AWG silicone and XH housings and headers all in
hand, each T-piece is made from parts:

```
machine header <-[XHP female, crimped]- 26 AWG -[B*B-XH-A, soldered]-> machine's harness plug
                                                  |  each branched pin also carries
                                                  +- 26 AWG -[XHP female, crimped]-> box   (no resistor: all on the board)
```

That is the first fallback above ("solder directly to a `B4B-XH-A`'s
pins"), promoted. What it buys: **a ruined piece costs a contact, not the
only lead of its size**, and pin order is set by you and checked by meter
rather than inherited from a lead that may be mirrored.

**What it costs, and the rule for each:**

- **Two wires on one header pin at 2.54 mm pitch.** On J2, pos 1 (+5 V)
  sits beside Steam: a solder bridge there starts a steam cycle.
  **Meter every adjacent pair for no continuity before any heat-shrink
  goes on.** The 4.8 / 6.0 mm adhesive heat-shrink is too big for a single
  pin: either sleeve each pin with ~1.5 mm heat-shrink, or join the branch
  to the pass-through wire a few cm before the header so each pin carries
  one wire.
  **The same rule covers J4 by name: `+` passes through between `T` and
  `#`, both of which carry two wires.** A `+`–`T` bridge shorts the
  IRM-03-5 sensor rail to ground and a `+`–`#` bridge ties it to the
  open-collector output — both break the J4 `+` rule. On J5 a
  `VSS`–`ESD1` bridge holds SDA low and an `ESD4`–`Disp-P4` bridge loads
  `Disp-P4`.
- **The solder joints take all the strain**, and the machine has a
  vibratory pump. Adhesive-lined heat-shrink over the whole header back,
  a cable tie behind it; a scrap of perfboard under the header if that is
  still floppy.
- **A heated XH header pin can walk in its housing.** Solder with a spare
  `XHP` mated onto the header, which holds the pins aligned and sinks heat.
- **Mate each header with the machine's real harness plug before
  soldering anything.** This file has been caught by a listing twice.

**No T-piece carries a resistor (decided 2026-11-05).** Every series leg
is on the board — J2's since 2026-11-03, J4's and J5's since 2026-11-05 —
and the T-pieces are plain wire. That gives up the chafe argument in
`docs/phase-0-status.md`, deliberately: the operator accepted the
cable-fault risk, which for J2 was already gone. *(Until 2026-11-05: "The
series resistors stay at the source — header pin → resistor → 26 AWG".)*

**Per connector:** J5 branches `VSS`, `ESD1` and `ESD4`, all direct —
**three branches, `Disp-P4` passes through unbranched** (see §3). J4
branches `T` and `#` direct; `+` passes through only. J2 branches all
five. *(Until 2026-11-05 `ESD1`/`ESD4` branched through 8.2 K and `#`
through 100 K.)*

**Order:** a practice piece first, then J5 (critical path), J4, and J2
last — it carries pos 1 beside the direction lines.

**Each finished piece:**

- **Pass-through, position by position — the soldered header can be
  wired mirrored exactly as a balance lead can**, because you solder it
  from the back. With both latches facing up (steps 1–4 of the pin-by-pin
  check above), XHP cavity N must read ~0 Ω to header pin N **and open to
  every other header pin**. A mirrored J5 puts machine `VSS` on `Disp-P4`.
- **Branch** as the pre-power table in `docs/board-and-perfboard.md` says.
- **No adjacent pair continuous**, on the header and on both plugs.
- **A pull test on every crimp.**

### If the pigtails turn out to be PVC

Only relevant if you end up with a PVC kit rather than a silicone one.
PVC pigtails are UL1007/UL1571, rated **80 °C**; silicone is ~200 °C. That
decides where each goes rather than which to buy:

- **PVC for the T-piece only** — the 100–150 mm that lives inside the
  loom. Ascaso's own display harness on that exact path is PVC, so ambient
  there is below 80 °C by the manufacturer's own reckoning, and the tap
  runs beside it in the same space.
- **Silicone for the run out of the machine** to the ESP32 box. That is
  the leg whose routing is your decision and whose length is real.
- **Splice with adhesive-lined heat-shrink**, joints staggered a few cm
  apart so the bundle has no single fat lump that will not sit in the loom.

Either way, route the outbound leg **with the existing loom**, which is
already routed around the heat — not over the top of the boiler to reach
the back panel.

**Do not substitute mains/building wire.** H07V-K and similar are wrong on
three counts, two of them counterintuitive: the smallest size the
designation covers is 1.5 mm², against a 0.08–0.33 mm² crimp range, so it
does not fit the contact or the housing; its PVC is rated **70 °C**, which
is *worse* than the pigtails' 80 °C (450/750 V is a voltage rating, not a
thermal one); and "K" means fine-stranded for fixed installation, not
flex-rated for a vibratory pump. If buying Lapp, the right part is
**Ölflex HEAT 180 SiF in 0.25 mm²** — silicone, 180 °C, inside the crimp
range.

**Ambient at J5 is inferred, not measured.** If you want it settled, buy
the multimeter with a **K-type thermocouple** (most €30 ones include one),
tape the bead to the J5 harness, run to steam, soak 20 minutes, read it.

---

## 3. The J5 T-piece (0e — critical path)

The four stub wires soldered to J5 for the 0b capture **were removed**, so
nothing can be captured or logged from the display bus until a tap exists
again. An in-line T beats re-soldering stubs: reversible, and it cannot
leave the machine unable to run.

| Item | Qty | ~€ |
|---|---|---|
| **`XHP-4` ×2 crimped + `B4B-XH-A` soldered** — the build T-piece, §2 "The build T-pieces" | 1 set | in stock |
| ~~**3S** balance extension lead (**4**-pin, male↔female)~~ — the bench T-piece; **superseded for the build 2026-11-05** | 1 | — |
| ~~— optional — pre-crimped XH kit, for detachable tap ends~~ **NOT BOUGHT 2026-10-28 — crimp set instead, see §2** | — | 0 |
| — fallback — `B4B-XH-A` header + perfboard | 5 | 3 |
| — fallback — Ascaso display harness `I.4312` (spare) | 1 | 10–20 |

**Bought**, as part of the mixed pack in section 1 — one 3S, no spare.
Practise on the 5S and 6S first; neither has a connector job (see section 1).

*(Until 2026-11-05: "A 3S balance extension, solder and heat-shrink is the whole T." The build T-piece is now crimped plugs plus a soldered header — §2.)* Ascaso's own spare
harness, **part `I.4312`** (mainboard is `I.3957`, matching the board
silkscreen), is the last fallback if anything about the generic connector
turns out not to mate — cut it and both ends are guaranteed by
construction. Worth knowing the part number exists; not worth buying first.

**From 2026-11-05 the build T-piece branches THREE conductors, not
four**: `ESD1`, `ESD4` and ground, all direct — the two 8.2 kΩ sit on the
board.
**`Disp-P4` passes straight through and is not branched** — its branch
only ever ended at a board hole that connects to nothing, and a wire out
to the one line that must never be loaded is risk with no use. **The box
end stays an `XHP-4` with cavity 4 empty**: a 3-pin plug would mate the
J4 header. *(Whether a smaller XH plug can be forced offset into a larger
shroud — J4's into J5's header, and J4's or J5's into J2's — is untested;
check it by trial before relying on the pin counts as keying. The list
read "J4's into J5's header, J5's into J2's" until 2026-11-05.)*
*(Until 2026-11-05: "Wire the T straight through and branch **all four**
conductors: `ESD1`, `ESD4` and `Disp-P4` each through an 8.2 kΩ, ground
directly" — which is how the bench T-piece is built.)* Ground gets
no resistor — it is the reference both shunts return through. An 8.2 kΩ
there lifts the ESP32 ground **~1.9 V** (1.85 V open-drain, 2.07 V
push-pull) and cross-couples the channels, which breaks the divider
outright.

On the bench T-piece, `Disp-P4` is branched but **terminated at nothing** — a labelled test
point. **Sensing it through a divider is NOT safe either**, which this
paragraph said until 2026-10-12: its pull-up strength is unrecorded and it
reaches the MCU through R32 = 100 K, so a 23.2 K divider can drag it under
1 V — and **what that does is UNKNOWN**, which is the honest reason to fit
nothing. (This said "the MCU then reads a button held down permanently" until
2026-10-12. CLAUDE.md retracts that wording: this repo's own 2026-10-03
result, 344 s of live bus, establishes that `Disp-P4` is **not** the button
line — the buttons are bits 49/58 of the 67-bit frames. The conclusion is
unchanged; only the mechanism was wrong.) Driving it is
worse again. It gets **no load at all**, which is what is built. Full
reasoning in `docs/phase-0-status.md`; CLAUDE.md carries the same correction.

**`ESD4` (pin 3) is the clock, `ESD1` (pin 2) the data** — settled
2026-10-03, see CLAUDE.md.

---

## 4. Resistors

Buy the load-bearing values as dedicated bags rather than relying on an
assortment kit — **1 % metal film, 1/4 W**. Cheap E12 kits are 5 %, and
while both dividers survive that (J4 +271 mV, 0c +110 mV), the margins are
tighter than they need to be for the sake of a few euro.

| Value | Qty | Where |
|---|---|---|
| 8.2 kΩ | 13 *(9 until 2026-11-05, which omitted the four base resistors; 10 with `Disp-P4` before that)* | **LED-driver base resistor ×4** (`docs/board-and-perfboard.md`, LED-driver cells); 0e series leg (**×2** — `ESD1`, `ESD4`; ×3 with `Disp-P4` until 2026-11-05), **on the board below the J5 header, for the build** (2026-11-05; the bench rig still has them in the T-piece); **0e shunt legs, ×4 — two in series per leg to make 16.4 kΩ, on `ESD1` and `ESD4` only** (new 2026-10-19, replaces the 15 kΩ); 0b analyser tap (×3). **25 in stock before the build** — 13 needed, plus the J4 analyser one (row below); recount before ordering. |
| 15 kΩ | 10 | **SUPERSEDED for 0e — do not fit.** Was the 0e divider ground leg; it fails its tolerance corner at −70 to −87 mV (2026-10-19). **Use 2 × 8.2 kΩ in series = 16.4 kΩ** per leg (**×2** — `Disp-P4` stays unterminated). Both in stock, no new parts. |
| **10 kΩ** | **25** | **'221 input pulls, ×7 — five `A` pull-ups to 3V3 (four drive channels and the gate) and two `R` pull-downs (GPIO38, the gate's `R̅`, and the drive channels' tied `R̅` net) (`docs/phase-0-plan.md`, "An arm gate"; ×5 from 2026-10-29 until the gate, 2026-10-30).** **25 held, COUNTED by the operator 2026-10-29**, which is the grade `docs/reference/taps-and-dividers.md` asks for ("in stock should mean counted"). Seven needed, eighteen spare *(five and twenty until 2026-10-30)*. *(This cell read "in stock per the operator — count not taken" for part of that day, and a draft before it claimed five of the 15 kΩ bag instead; 10 K is held and is the conventional value, so the 15 K stay with their 0e supersession note.)* |
| 150 kΩ | 10 | 0c switch divider, series leg (**×4** — all four J2 lines), **on the board at the J2 header, for the build** (decided 2026-11-03, so the drive reaches the raw lines; the bench rig still has them in the T-piece). **In stock 2026-10-07.** |
| 220 kΩ | 10 | Ground leg: **×4 at J2** (1Cup, 2Cup, Steam, Water) **+ ×1 at J4** = **5**. **In stock.** |
| 10 nF ceramic | — | **CANDIDATE, do not buy yet.** ×1 across the J4 220 K shunt, 218 Hz. Nothing has been fitted and there is no before/after; it may raise the glitch count by slowing the falling edge to ~1.1 ms through the noise band. Decide after the re-measurement in `phase-0-status.md`. |
| 470 pF ceramic | 2 *(×10 ordered)* | **CANDIDATE, weaker case than J4's.** ×2 across the J5 shunts — **now 16.4 kΩ, not the 15 kΩ this row used to name**, so the sizing in `docs/reference/taps-and-dividers.md` needs redoing — **and it was bought anyway**: 470 pF NP0 ×10 is on the 2026-10-27 Reichelt order (§1). Having the part does not retire the resizing; the row's precondition is simply now unmet rather than pending. *(This said "before it is bought" until 2026-10-29.)* **Never 10 nF** (69 µs against 36 µs clock highs stops the bus decoding). But the J5 drops are **not coupling, and their cause is unidentified** — `docs/reference/taps-and-dividers.md` is normative and retracted "serial polling" on 2026-10-19. `phase-0-status.md` already carried this value as a contingent remedy after raising the shunt to 16.4 K — **that raise is no longer contingent; the capacitor still is.** |
| 1 kΩ | 10 | 0d flowmeter, **at PA8/PA9 only** — the board side, after its own conditioning. **Never at J4.** Also the **five `Q` readback series resistors** — four drive channels and the gate (2026-10-30) — **if the proposed 1 K holds; the value is OPEN** (`docs/phase-0-plan.md`). **In stock.** |
| 8.2 kΩ (J4) | — | **J4 ANALYSER tap only: 8.2 kΩ, one channel, `#` only, no shunt.** The ESP32 tap at J4 is **100 K + 220 K** — see the 0d entry in `docs/phase-0-status.md`. Covered by the 8.2 kΩ bag above. |
| **330 Ω, 1 %** *(390 Ω only for a box that stays cool — "cool" is undefined: no ambient has been measured inside the box, so read this as "only after measuring it"; see the 85 °C note under "Datasheet read")* | 20 | **PhotoMOS LED drive, ×4 — ORDERED 2026-10-27 (Reichelt, ×25); §1 is normative.** *(Read "NOT IN STOCK, added 2026-10-12" until 2026-10-29.)* AQY212EH is guaranteed to operate at 3.0 mA **at 25 °C** (see the 85 °C note under "Datasheet read") and wants 5–30 mA (C, 2026; 5–10 in A and B); 330 Ω from 3.3 V gives ~6 mA nominal. **Do not substitute the in-stock 1 kΩ** — it gives ~2 mA, above typical and below guaranteed, which is the one range that works on the bench and fails in service. 680 Ω if driving from 5 V instead. <!-- fact:led-drive-resistor 330 Ω, 1 % --> <!-- fact:photomos-guarantee-25c 3.0 mA at 25 °C --> |
| **100 kΩ** | 10 | **0d J4 divider, series leg (×1)** — the chosen value since 2026-10-08; **on the board below the J4 header, for the build** (2026-11-05; the bench rig still has it in the T-piece). Also the **base-emitter resistors (×4)** for the LED drivers, added 2026-10-12: with the '221 pulled from its socket — a deliberate third disable — four bases would otherwise float with the rail up. **In stock.** |
| 120 kΩ | 0 | **NOT in stock.** Recorded as in stock on 2026-10-07 from a verbal report; the bag held 100 K and 150 K. Superseded by 100 kΩ, which has ~double the margin — not needed. |
| E12 assortment kit, 1/4 W | 0 | **Not required.** It covers no named requirement, and cheap kits are 5 % where the rows above are 1 %. Both dividers survive 5 % (J4 +271 mV, 0c +110 mV — the J4 figure was +96 mV while 120 K was specified), and 100 kΩ is already in stock. |

Three of these are load-bearing — 0c is in CLAUDE.md, 0e and 0d are
worked out in `docs/phase-0-status.md`. Repeated here because getting any
of them wrong is expensive, and one of them already was — the 0d tap made
the machine fault and stop, which was loud rather than silent, but only
because the machine caught it:

<!-- fact:divider-j2@1 150 K / 220 K -->
- **0c must be 150 K / 220 K, never 220 K / 220 K.** 220/220 gives 2.50 V
  against an ESP32-S3 VIH of 2.475 V. Supply tolerance alone eats that
  margin and a pressed button reads as not pressed.
- **0d's J4 ANALYSER tap is 8.2 K series, one channel, `#` only, ground
  to `T` direct.**
  <!-- fact:divider-j4@1 100 K + 220 K -->
  The **ESP32 divider at J4 is 100 K + 220 K → 3.13 V**,
  solved 2026-10-04 from a measured 10.04 kΩ pull-up and 147.4 kΩ
  pull-down. **Do NOT substitute 150 K / 220 K** — it is in stock, it
  looks fine at 2.71 V, and it fails on tolerance stacking exactly as
  220 K / 220 K does for 0c. CLAUDE.md's conditioning table gives 1 K for the
  *board* side at PA8/PA9 and 100 K + 220 K at the connector; the `+`
  rule sits in its own block beneath it.
- **`+` is read-only, high-impedance meter only.** No input clamp — no
  analyser, no GPIO, no divider — **and nothing that sources or sinks
  current: never power the ESP32 from it.** It is the machine's sensor
  rail off a 3 W IRM-03-5. A 20 MΩ DMM is fine, and is how its 5.0 V was
  read on 2026-10-04. Clamping `+` is what the leading
  hypothesis for the `E01` would make dangerous, and it has not been ruled
  out. The mechanism is **not** established; see the 0d entry before
  treating this as settled history.
<!-- fact:divider-j5-shunt 16.4 K -->
- **0e is 8.2 K / 15 K as built on the bench rig, and that FAILS its corner (−70 to −87 mV).
  Fit 8.2 K / 16.4 K** — two 8.2 K in series for the shunt, 25 in stock, no
  new parts. *(Done: fitted on the perfboard, live on the machine since
  2026-11-13; the stock count predates the build.)* **+18 mV** at the pessimistic floor corner, and the clamp is not
  conducting at the ceiling corner. *(A draft said "buy nothing yet" on the
  grounds that no value satisfied both ends; that rested on treating VDD + 0.3
  as a hard wall, when the 8.2 K series bounds clamp current — which this repo
  already argues elsewhere. Withdrawn.)* **Do not go to 23.2 K** — a draft
  recommended it on floor margin alone and it puts the clamp into continuous
  conduction. See `docs/phase-0-status.md`.
- **Do not enable an internal pull-down on 0e.** The internal ~45 K across the
  shunt leg drops the open-drain case below VIH — **2.41 V at the specified
  16.4 K**, against a 2.475 V VIH. *(`main.cpp` quotes 2.33 V, which is 15 K
  arithmetic; the warning holds at either value and `main.cpp` is annotated.)*

---

## 5. Build and enclosure

| Item | ~€ | Notes |
|---|---|---|
| ~~PTFE or fibreglass sleeving, 2–4 mm, 200 °C+~~ **WITHDRAWN 2026-10-28** | 0 | Silicone wire is good to ~200 °C on its own, so this was for abrasion and for anything routed near the boiler or group (ordinary PVC sleeving and standard heat-shrink are not). **Not being bought: the T-pieces are being fabricated SHORT**, which takes the wire out of the hot zone instead of insulating it there. Operator's call, and it addresses the cause rather than the symptom. **Reinstate this row if the T-pieces end up long after all** — the reason the sleeving existed has not gone away, only the exposure it covered. |
| **Board wire: 24 AWG solid core, 7 colours** | 0 | **IN HAND, and this row did not exist until 2026-10-28** — the decision was settled in conversation a week earlier and never written down, so it fell out of the ordering. **Solid core, not the 30 AWG silicone** that `docs/phase-0-plan.md` used to price: silicone is stranded and floppy, which is right for a harness that must survive vibration and wrong for perfboard point-to-point. **The harness half of that job went to 26 AWG silicone, bought the same day (§1)** — so 30 AWG was replaced by two wires, not dropped; the plan's row is struck. **No bare bus wire is needed** — one of the seven colours serves as the ground bus; bare tinned wire only buys soldering anywhere along a run without stripping. **Spend four colours on the J2 direction lines**, because **2Cup is position 3 and 1Cup is position 4** and reading that list as positional swaps the shot with the clean cycle — a mistake that stays silent until a shot comes out as a flush. |
| Heat-shrink assortment, **adhesive-lined** | 6 | Strain relief at the T-piece branches, and over the stripped window. Adhesive-lined or nothing — plain heat-shrink is not insulation on its own. |
| Breadboard, 830-point | 6 | For the **J5 bench test before the perfboard**. **Corrected 2026-10-12:** a DevKitC-1 straddles a standard board with its headers in columns **A and I** — 1.0 in row-to-row — so **one row (J) stays free**, not none as this line said. The advice is unchanged and was followed: put only the resistor junctions on the breadboard and jumper across to the devkit's headers. Note that is exactly why the ESP was NOT seated during the bench sessions, which a later commit wrongly cited as proof of the pin pitch. |
| **Jumper wires, male-female AND male-male** | 6 | The easily-forgotten part. M-F reaches the devkit header pins from the breadboard. |
| **XH board headers: 3, 4 and 5 pin** | 3 | **×5 each, decided 2026-10-12.** The perfboard gets one socket per harness: **3-pin J4** (`B3B-XH-A`; the plug's **middle** cavity is left unpopulated so `+` never enters the box, 2026-11-03; `docs/board-and-perfboard.md` has the pins), **4-pin J5** (`B4B-XH-A`), **5-pin J2** (`B5B-XH-A`). **The pin counts self-key** — nothing can be cross-plugged, so do not standardise them to one size for tidiness. **SIDE-ENTRY (90°), DECIDED BY PURCHASE 2026-10-28.** This row said *"side-entry `S`-series if the printed box has a side gland; decide before designing the box"* — that is now settled, and settled the way the row anticipated. **The harnesses leave the board SIDEWAYS, parallel to it**, so a side gland is the natural placement and the box needs side clearance for the plug body plus wire bend radius rather than headroom above the board. **It can therefore be flatter than the 40 mm height the box note carries** *(the plan dimensions beside it are withdrawn; the 40 is retained as a bound — see "The box has no dimensions any more")* — and it must be **WIDER in plan** to pay for it, which is the half of that consequence the box row carries. **Provenance, and gender: see under this table.** |
| Perfboard **10 × 10 cm, FR-4** ×5 + **FEMALE** pin headers ×5 | 10 + 4.59 | **SIZE AND MATERIAL BOTH SUPERSEDED 2026-10-28 — see the note below this table.** Ordered: FR-4, 1.6 mm, 2.54 mm pitch, 1 mm holes, **1295 holes as listed; the delivered board counts 35 × 38 = 1330** (2026-11-03), five boards. **Female** headers so the ESP32 sockets in and comes out — soldering the devkit down means it cannot be swapped or easily reflashed. **Buy 5 header strips**: 1×40 is the standard item, you cut each to 22 (losing the position you cut through), you need two, and female strips do not snap cleanly like male ones so the first one is practice. **The €10 is the five boards alone** — §1 prices the female strips separately at €4.59 (CHANZON ×10). *(This row priced both at €10 until 2026-10-29, as did `docs/phase-0-plan.md`, which also folded in the DIP-16 sockets at a further €2.19.)* |
| ~~Second mixed balance-lead pack~~ **WITHDRAWN 2026-11-26** | 0 | No balance lead is needed: the T-pieces were made with the crimp set (2026-11-05) and the PCB replaces them with on-board pass-throughs (§1, *Outstanding*). *(Was €7:)* **Insurance.** The 4S is the only lead that fits J2 and there is no spare if a strip-and-solder goes wrong. The T-pieces are the most laborious part of the build and the pack is seven euro. |
| ~~ABS project box, ~120 x 80 x 40 mm~~ **PRINTED, not bought** | 0 | ESP32 mounts **outside** the machine. **The plan dimensions are WITHDRAWN and only the 40 mm height is retained, as a bound — see "The box has no dimensions any more".** Both earlier figures were sized to boards this project no longer builds: ~120 × 80 to a 5 × 7, then ~110 × 100 × 40 to a 70 × 90. **PETG or ASA, not PLA** — it lives beside an espresso machine and PLA softens around 60 °C. **SETTLED 2026-10-23 — print it LAST, build ONE board.** It still has to clear **three** harnesses (J5, J2's five wires and four dividers, J4), now leaving **sideways**. |
| Cable gland or grommet | 3 | Where the harness leaves the case |
| Nylon cable ties / adhesive tie mounts | 4 | Keep the tap away from the boiler and off moving parts |

**Provenance, because this repo has been caught by exactly this before:** the AliExpress listing calls these parts *"XH 2.54mm **Vertical**"*, and they are **not** — they are right-angle, confirmed from the parts in hand. This file already records a listing whose spec table said "JST EH" for a part that was plainly XH, and draws the rule from it: **verify by mating, not by reading.** A first draft of this entry took "Vertical" from the listing and wrote the opposite consequence — the harnesses leaving *upward* and a side gland being ruled *out* — which is the same error the EH/XH paragraph was written to prevent, committed four paragraphs away from it. **Gender:** the board takes the **male** headers and the cable end takes the **female** housing — 550 of them came with the crimp set (§1); the pre-crimped kit this sentence used to name was not bought. **XH has no cable-mount male part at all**, and no crimper creates one, which is why the machine end still needs balance extension leads.

**That paragraph lived INSIDE the table until 2026-10-28, and it broke it.** The header row above was left unterminated and the provenance text followed a blank line, so the table ended at the XH row and **every row under it — perfboard, balance leads, box, gland, cable ties — rendered as plain text.** The same commit that added the provenance added the defect. A cell cannot contain a blank line; anything that wants a paragraph of its own belongs under the table, as this now is.

### The board is 10 × 10 FR-4 — SUPERSEDES "7 × 9", 2026-10-28

**Size.** `docs/board-and-perfboard.md` chose 7 × 9 over 5 × 7 explicitly
*"for soldering room rather than necessity: 560 contiguous holes against
216"* — and **560 assumed a nominal 27 × 35 board**. The commodity 7 × 9
actually on offer was **24 × 30 = 720 holes**, giving **390 beside the
devkit**: a 30 % cut in the one quantity the decision was made on, and
below even that file's own pessimistic "often ~24 × 34" hedge.

| board | holes | free beside the devkit |
|---|---|---|
| 5 × 7 — rejected, *nominal* | 19 × 27 = 513 | 216 |
| 5 × 7 — rejected, **as the hedge expects** *(24 rows: shorter than the devkit's ~25-row body)* | 18 × 24 = 432 | 168 |
| 7 × 9 — **as assumed** | 27 × 35 = 945 | 560 |
| 7 × 9 — **as actually sold** | 24 × 30 = 720 | 390 |
| **10 × 10 — received** <!-- fact:perfboard-grid 35 × 38 = 1330 --> | **35 × 38 = 1330** *(counted on the delivered board 2026-11-03; 35 × 37 on the listing's photo)* | **912** |

**The deciding argument is invariant-1 adjacent, not comfort.**
`docs/phase-0-plan.md` requires pos 1 to be *"physically segregated in the
harness **and on the board** — its own conductor run, maximum spacing from
the four direction lines, and no shared via column"*. "Maximum spacing"
costs holes: **58.4 mm of it on 10 × 10 against 30.5 mm on 7 × 9** — 23 and
12 pitches of a 24- and 13-column free field. A cramped board is where that
requirement gets quietly traded away.

*(Those were ~61 and ~33 until 2026-10-29 — the column count quoted as a
dimension, one pitch too many each. `docs/board-and-perfboard.md` is
normative and carries the correction in full; the 1.9× ratio the decision
rests on is unchanged.)*

**And the objection that would normally kill a bigger board does not apply
here** — the box is printed last and sized to the finished board, on the
operator's own printer, €0. The note below already retired the premise that
the box constrains the layout; this is that retirement being spent.

Two numbers to keep: **the devkit body covers ~25 rows, not its 22 pin
rows** (the PCB overhangs ~5 mm at each end), so budget against the
outline; and **count the holes on arrival — done 2026-11-03: 35 × 38 =
1330.** The listing's photo had given 35 × 37, the vendor's 1295 to the
hole, and both were one row short of the board in hand. *(This said "done 2026-10-29" for part of that day.)*
Before the photo count, the one hole count ever read off a listing
(24 × 30) had disagreed with this repo's derived nominal (27 × 35), not
with the vendor's label, and nothing had been counted at all.

**Material: FR-4, not FR-2 phenolic.** A ten-pack of brown
*Holzleimplatte 94HB* was the cheaper candidate and was rejected: phenolic
pads are glued to the substrate with no plated barrel, so they lift under
heat. **This board will be reworked** — the one-shot RC was chosen by
measuring one pair on the bench *("is unchosen and there is a six-point sweep to
run through it" until 2026-11-03)* — and a lifted pad under a
photoMOS is an invariant-1 question, not a cosmetic one. FR-4 at 1.6 mm
fixes the adhesion; plated-through would be a bonus and the listing does
not state it. **The pack is five boards, which covers practice, spare and
service**, so the phenolic pack was not bought at all.

**This said "five boards ARRIVED" until 2026-10-29, and §1 says they are in
transit.** Same file, same day, two states for one item — written from the
listing, where "5 pcs" is a pack quantity, not a delivery. **§1 is
normative on status**, so in transit it is; the Received table does not
list the perfboard either, which makes it two statements against one.
Nothing downstream turns on the difference except the one thing that does:
**an arrived board can be counted — still owed.** **[SUPERSEDED 2026-10-29
by the photo count below: "the 35 × 37 grid above is inferred from the
listing's 1295 rather than counted — and 1295 = 36² − 1, so the competing
reading is 36 × 36 = 1296, one hole off the vendor's number on a board sold
square. On 36 × 36 free-beside is 900 not 888, the hole field is
88.9 × 88.9 mm not 86.4 × 91.4, and the pos-1 span is 24 pitches =
60.96 mm. Neither reading is favoured here; 36 × 36 needs the listing's
count to be wrong by one."]** Count it when the pack lands, and if that
contradicts 35 × 37, this section, `CLAUDE.md` and
`docs/board-and-perfboard.md` all move. **PHOTO-COUNTED 2026-10-29:
35 × 37** — 35 along one axis, A–Z then A–K along the other, read off the
listing's product photo while the pack is still in transit. Nothing moves;
the 36 × 36 reading is retired, because it would now need the vendor's
number and the vendor's photo both wrong. **[SUPERSEDED 2026-11-03: the
pack arrived and the delivered board counts 35 × 38 = 1330. That
contradicts 35 × 37, so this section, `CLAUDE.md` and
`docs/board-and-perfboard.md` moved, as the sentence above required.]** *(This
said "COUNTED 2026-10-29" without the "photo" for part of that day, in a
paragraph that had just explained the boards were in transit.)*

### The box and the board count — SETTLED 2026-10-23

**Print the box LAST, and build ONE board in service.**

**The premise that forced this early was stale.** The box row read *"the box
is the item with lead time, so it should not be the thing that forces the
layout"* — true when the box was an ABS part to buy, **false now it is
printed**: hours, on the operator's own printer, €0. A printed box is the
*last* thing made, sized to the finished board, not the constraint that
forces its shape.

**One board, and the deciding argument is invariant 1 rather than space.** A
sense board plus a drive board means **J2 position 1 (+5 V common) hops
between boards** — the conductor the 0c entry already records as buying a new
failure mode, +5 V through R45 running 2.54 mm from four direction lines,
where a whisker or bridge starts a cycle and reprograms the stored timer
within 2 s. A board-to-board hop adds exposure on exactly that path in
exchange for soldering comfort. **Keep a spare**: the second board is the
practice piece, and it is cheaper than discovering a ruined one with copper
committed. *(This said "still buy two … at ~€3" until 2026-10-29. The
quantity and the price are both superseded by what was actually bought —
**five boards in one pack at €10** — and the argument is over-covered
rather than changed: five is practice, service and spare. §1 is normative
on what was ordered.)*

**Space is tight but was never the binding constraint**, against **~54
discrete parts (~45 resistors, 4 BC547, 5 timing caps), 7 sockets (three
DIP-16, four DIP-4)** and 3 XH connectors *(said "~29 discrete parts, 5
sockets" until 2026-10-29 — the single-'221 count — ~42 parts / 6
sockets until the arm-window gate, 2026-10-30, ~47 parts (~38 resistors)
until J2's 150 K came onto the board, 2026-11-03, and ~51 parts (~42
resistors) until J4's and J5's series legs did, 2026-11-05)*:
<!-- fact:dip4-sockets four DIP-4 -->

| board grid | free beside the devkit | free underneath it |
|---|---|---|
| 27 × 35 — 7 × 9 *nominal* | 560 holes | 198 |
| 24 × 34 — 7 × 9, the generic hedge | 442 | 198 |
| 24 × 30 — 7 × 9 **as actually sold** | 390 | 198 |
| **35 × 38 — 10 × 10, received** *(counted 2026-11-03; 35 × 37 on the photo)* | **912** | 198 |

**This table carried only the first two rows until 2026-10-29**, so the
section arguing space was never binding was still arguing it about a board
that is not being built on — and its "commodity" column was **24 × 34**
while the table under "The board is 10 × 10 FR-4" had already settled on **24 × 30** as the
board actually on offer. Both are kept: 24 × 34 is the generic hedge from
`docs/board-and-perfboard.md`, 24 × 30 is this specific listing. The
conclusion survives all four rows, which is the point of showing them.

**"Free underneath" is 198 on every row because it is not a property of the
board** — it is the devkit's own 9 free columns × 22 pin rows. It cannot
grow by buying a bigger board, which is worth knowing before anyone plans
to put the dividers there.

**Resistor count, corrected.** A draft of this note said "only 9 resistors are
on the board", which counts the **sense** side alone — 4 × J2 shunt, 1 × J4
shunt, and 4 × 8.2 K making the two J5 shunts, every series leg living in its
T-piece. **Since 2026-11-03 J2's four 150 K series legs are on the board too,
at the J2 header, and since 2026-11-05 J4's 100 K and J5's two 8.2 K, so the
sense side is 16** *(13 from 2026-11-03, 9 before)*. **The actuation block adds ~29 more**: 330 Ω, 8.2 K and 100 K per
photoMOS × 4, **five '221 timing resistors — one `R_X` per channel, and
2026-10-29 made it one channel per photoMOS; the fifth is the gate's** —
**seven 10 K pulls on the '221 inputs** (five 2026-10-29; the gate's `A̅`
pull-up and the second `R̅` pull-down 2026-10-30) and **five `Q` readback series resistors (2026-10-30) — 1 K proposed, value
OPEN** (`docs/phase-0-plan.md`, OPEN block). **~45 in total** *(~42 until J4's and J5's series legs came onto the board, 2026-11-05; ~38 until J2's 150 K did, 2026-11-03; ~34 before the gate)* *(~23 until the pulls were
added; ~28 for part of 2026-10-29, still counting the two timing resistors
of the single-chip design in the commit that moved to four channels)*, and
the "space was never binding" conclusion rests on the right number, not the
flattering one.

*(A draft also argued "two boards did not fit the box anyway" — 140 × 90 or
70 × 180 against ~110 × 100 internal. **That is circular** once the box is
printed last and sized to whatever is built, and the 110 × 100 is withdrawn
besides. The non-circular objection is height: two boards stacked over a
socketed devkit do not fit 40 mm — and that argument gets **stronger**, not
weaker, now the side-entry headers let the box be flatter than 40 mm.)*

---

### The box has no dimensions any more — 2026-10-28

**`~110 × 100 × 40 internal` is withdrawn. It was sized to a 70 × 90 board,
and the board is now 10 × 10.** Taken literally it gives **10 mm of
clearance on one axis and none at all on the other** — and that is before
standoffs, wall thickness or a single connector. The figure survived the
7 × 9 → 10 × 10 supersession three rows above it in the same table.

**It is the second time this number has outlived its board.** `~120 × 80`
was chosen for a 5 × 7 and did not fit the 70 × 90; `~110 × 100` was chosen
for the 70 × 90 and does not fit the 10 × 10. Both were written as
specifications when the only thing either one really recorded was the board
of the week. `docs/phase-0-plan.md`'s box row said *"the 70 × 90 one"* as
though that were still the board, and is corrected in the same commit.

**No replacement plan figure is given here, deliberately — the 40 mm height
alone is retained, as a bound, stated at the end of this section.** The box is printed
last, on the operator's own printer, sized to the finished board — that is
the whole point of the 2026-10-23 decision above, and putting a number back
in would re-create the defect a third time. What follows are the
*constraints*, which are what a printed box actually needs:

- **In plan: the finished board plus the harness side.** The hole field is
  **86.4 × 94.0 mm** centre to centre (34 and 37 pitches at 2.54 mm — 35 × 38,
  **counted on the delivered board 2026-11-03**; the photo's 35 × 37 gave
  86.4 × 91.4 and the 36 × 36 reading 88.9 × 88.9), and
  the outline is bigger by whatever the edge margins turn out to be.
  **MEASURE THE BOARD** — "10 × 10" is a label, not a measurement. *(This
  said "the centimetre label has been wrong twice" until 2026-10-29, then
  "two listings have disagreed with their own label" for a day, and neither
  is right. The one hole count ever read off a listing, 24 × 30, disagreed
  with THIS REPO'S derived nominal 27 × 35 — not with the vendor's "7 × 9",
  which a 24 × 30 grid fits — and "5 × 7 ones at 18 × 24" is a generic hedge
  from `docs/board-and-perfboard.md`, not a listing. Until 2026-11-03 no board
  in this project had been counted in hand; the 10 × 10 was counted on its
  listing photo on 2026-10-29, and on delivery on 2026-11-03. Two drafts of one sentence promoted an
  ungraded claim instead of grading it, and a third said "counted" of a
  board in transit.)*
- **On the harness side, add plug body plus wire bend radius** — the
  headers are **side-entry**, so this is in-plane clearance, not headroom.
  **Do not use the 5.7 mm from the XH/EH section for it**: that is the
  *mating depth* that discriminates XH from EH, not the length of the plug
  body, and the bend radius of 26 AWG silicone on top of it is unmeasured.
  Measure a plug with a lead in it.
- **In height it can be under 40 mm**, which is the side-entry headers'
  one gift: socketed devkit plus board, no connector standing proud.

**The 40 mm is the one component of the withdrawn figure that SURVIVES.** It
is not a specification — it is an upper bound two live arguments already
reason from: the side-entry row in the §5 table ("flatter than 40 mm") and
the two-board objection under "The box and the board count — SETTLED
2026-10-23" ("two boards stacked over a socketed devkit do not fit 40 mm").
Withdrawing it silently would have pulled the floor out from under both,
and for a day this file did exactly that: "no replacement figure" above,
"has no successor" in `docs/phase-0-plan.md`, and "retained" here. So: **the plan dimensions are withdrawn, the 40 mm height is retained
as a bound and nothing else is.**

**The two go in opposite directions and only one of them was written
down.** The side-entry row in the table above recorded "it can therefore be
flatter" and stopped — but the same decision pushes the box *wider in
plan*, on a board that had just gone from 70 × 90 to 100 × 100. The
flattering half of a consequence is the half that gets recorded.

---

**Power the ESP32 from its own isolated supply** (any ordinary USB phone
charger). The machine's 5 V comes from an isolated IRM-03-5 module, so
sharing ground is safe — but only because both sides are isolated. Do not
power the ESP32 from the machine.

---

## 6. Tools

| Item | ~€ | Notes |
|---|---|---|
| **Multimeter** | 25–40 | **Already ordered.** Continuity beep and auto-range are what matter; a **K-type thermocouple** would also settle the ambient-at-J5 question empirically. Its absence cost two full evenings of guessing at connectors from photographs. |
| ~~Digital calipers~~ **owned** | 0 | The *only* measurement that separates JST XH from EH is depth — 5.7 vs 3.8 mm. Identifying this by eye failed three times. |
| Headband magnifier | 15 | |
| Flux pen + 0.5 mm solder | 12 | |
| Temperature-controlled iron, fine tip | 40–60 | Only if the current one is not adjustable |

Already owned and working: SeenGreat SG-NANO-DLA-A logic analyser,
test-hook grabber clips, ESP32-S3-DevKitC-1 N16R8, 2 × Bookoo Themis.

**The analyser is not 5 V tolerant** despite the listing's "0–5.5 V" —
74HC245PW on a 3.3 V rail behind 100 Ω. The series resistors above are
not optional.

---

## 7. No longer "deliberately not yet" — Phase 1 parts, fitted in Phase 0

**This heading said "Deliberately not yet" until 2026-10-12.** The 2026-10-08
build decision populates and bench-tests these **now**, behind open jumpers,
rather than leaving footprints — so they belong in the Phase 0 order. See
`docs/phase-0-plan.md` and hard invariant 1 as amended.

**`docs/phase-0-plan.md` is normative on the counts and placement, and THIS
list is normative on part numbers and prices.** Split that way because the two
files briefly each declared the other authoritative for the same parts, which
leaves a disagreement with no resolution rule — and they had already drifted
apart on the transistor, the drive-current claim and the box.

### What to order — part numbers confirmed 2026-10-12

**Qty is what the build needs.** 0 means already held; a part in transit
keeps its need and says so in the cell. *(Two rows read 0 for a day on
2026-10-29 while their parts were in transit.)*

| Part | Qty | Why this one |
|---|---|---|
| **AQY212EH, DIP-4** | **8** | 4 in service, 4 spare. **DATASHEET GRADE since 2026-10-17** — see "Datasheet read" below for what was read and what it settles. DIP-4 through-hole, SPST-NO (1 Form A) **AC/DC**, 60 V peak AC/DC, 0.55 A continuous, 5,000 V AC I/O isolation, all confirmed against Panasonic's own tables — a 2011 catalogue and a 2005 mirror, **and since 2026-10-29 the current Panasonic catalogue (C, January 2026), which agrees on every number compared and widens the recommended LED current to 5–30 mA** (see below). *("The current per-part datasheet was NOT read" until that day.)* **Bare `AQY212EH` is the through-hole part; `…EHA` is the surface-mount terminal version, tube-packed, `…EHAX`/`…EHAZ` are the same SMD part on tape-and-reel (picked from the 1/2-pin or 3/4-pin side)** — so buy the bare suffix, and a listing that says `EHAX` is SMD whatever its photo shows. **Most listings are SOP-4 surface-mount, including other PhotoMOS families that carry no `EHA` suffix at all** — check the photo shows four long legs *and* that the printed part number is **exactly** `AQY212EH` with nothing after it (`AQY212EHA`, `EHAX` and `EHAZ` all *start* with `AQY212EH` and are all SMD). *(The "most listings are SOP-4" sentence is **listing grade** — an observation about sellers, not something any of the three datasheets read supports — and sits in a datasheet-grade cell only because it is a purchasing warning.)* |
| **`CD74HC221E`, PDIP-16** | **3 on the board** — 10 bought, see §1 | **DECIDED 2026-10-29: one CHANNEL per photoMOS → four channels → two dual '221s. A third carries the proposed arm-window gate, 2026-10-30, footprint reserved** (one channel; the other terminated). *(Read "2 on the board" until then.)* The per-device test the series pair exists for needs independent firing, and the plan's "three are on the order" was an estimate never ordered as three. **Verified 2026-10-12** against TI and Farnell: dual monostable, PDIP-16, 2–6 V, non-retriggerable ("once triggered, the outputs are independent of further trigger inputs"), active lifecycle, 5.2 mA output drive. `SN74HC221N` is scarce — TI is retiring PDIP. **A draft also listed `MC74HC221AN`, `TC74HC221AP` and `HD74HC221P` as equivalents; none could be verified**, and the nearest real hit, `MM74HC221AN`, is obsolete. Those were recollection. The `N`/`E`/`P` suffixes are through-hole; `D`/`PW`/`NS` are SMD. |
| **BC547 or 2N3904, TO-92** | 10 | **LED drivers, one per photoMOS.** **NOT the 2N7000**, which a draft of this row specified: its V_GS(th) is 0.8–3.0 V, so a worst-case part driven from 3.3 V logic has **0.2 V of overdrive** and R_DS(on) is only characterised at V_GS = 4.5/10 V. That is the same works-on-the-bench-fails-in-service trap as the 1 kΩ below, in the part bought to avoid it. A bipolar has no threshold lottery — 0.7 V of V_BE, cleared with enormous margin. **Base resistor 8.2 kΩ and base-emitter 100 kΩ, both in stock.** |
| **330 Ω, 1 %** *(390 Ω only for a box that stays cool — "cool" is undefined: no ambient has been measured inside the box, so read this as "only after measuring it")* | 20 | **ORDERED 2026-10-27 — ×25 on the Reichelt order, RECEIVED by 2026-11-03, see §1.** *(This said "the one resistor value not in stock" until 2026-10-29. "Not in stock" was true — ordered is not held. "The one" was false: 330 K and 470 K were equally out and went on the same order. A retraction here then called that "wrong three ways" and said the line was "reflowed by the commit that ordered it" — `git blame` says otherwise: the line was split on 2026-10-20 at `9e03a30`, the ordering commit carried it as unchanged context, and a 2026-10-29 commit re-joined it. The true part survives: two commits handled this line without reading it.)* See the LED arithmetic below **and the 85 °C note under "Datasheet read"** — the operate guarantee is 3.0 mA at 25 °C only, so the drive is sized with margin: both values clear the plotted 85 °C curve, 330 Ω at 1.85× and 390 Ω at 1.57×, and neither clears the extrapolated criterion B. <!-- fact:led-drive-resistor 330 Ω, 1 % --> <!-- fact:photomos-guarantee-25c@2 3.0 mA at 25 °C --> |
| **2-pin male header** | **4 per board, 8 with both** *(3 until 2026-12-06: the three disables, counted 2026-10-12, before the perfboard's selftest header (2026-11-03) and the PCB's JP4)* | the three disables and the selftest link (JP1–JP4 on the PCB; on the perfboard the selftest header is at L33–M33). Cut from a 1×40 male strip. **Three shunts, for bench tests only, kept outside the box** (§1, *Outstanding — for the PCB*). *(Until 2026-12-06: "**Buy no shunts** — open is the specified state and a loose shunt in the box is a hazard". Open stays the specified state on the machine; the bench test of the drive needs them closed.)* |
| ~~DIP-16 socket~~ **ALREADY HELD, TWICE OVER — see §1** | 0 | wire the socket, verify, *then* insert the '221 — 16 hand-wired joints with no heat near the part. Pulling the IC is also a third disable, stronger than an open jumper. **Twenty are on hand against the three this needs** *(three until 2026-10-29, two until the gate on 2026-10-30 — see the '221 row above)* (round-hole ×10 and `DIL16PZ` ×10, both received); §1 records the duplicate. |
| ~~Machined **round-pin** SIP socket strip 1×40~~ → **`DIL08PZ`, cut in half — ORDERED ×10, see §1** | 2 | **DIP-4 sockets are not a stocked item, and a SIP strip is not the only answer — SETTLED 2026-10-28.** A DIP-8 precision socket is 4+4 on **7.62 mm rows — the same row spacing and 2.54 mm pitch as the AQY212EH, which is itself 2+2**; cut one crosswise and each half is a 2+2 DIP-4 socket. *(This row said 4+4 "is exactly the AQY212EH footprint" until 2026-10-29. It is not — 4+4 is the DIP-8's own layout, and what matches is the row spacing and pitch, which is all the cut needs. The geometry was right and the sentence named the wrong part.)* Ten were ordered, giving twenty against the **four** DIP-4 sockets needed, so a ragged cut costs nothing. <!-- fact:dip4-sockets four DIP-4 --> *(The Qty cell read **3** until 2026-10-29, then **0** for a day, then **4** until 2026-10-30. **[SUPERSEDED 2026-10-30: "neither the ten ordered nor the four DIP-8s that eight DIP-4 sockets require. Three would have been short"]** — the board has four photoMOS in service, so it needs four DIP-4 sockets, which is two DIP-8s, and three was over rather than short. Where the eight came from is **INFERRED, not recorded**: the SIP row it replaced (`1885247`) cut "two per photoMOS", and two SIP pieces per photoMOS looks to have been carried over as two sockets.)* Soldering the photoMOS directly is still acceptable: a socket contact going intermittent fails **open**, which is the safe direction here. |
| ~~Film capacitors, ~0.47 / 1 / 2.2 µF~~ **ORDERED 2026-10-27 as a deliberate sweep, RECEIVED — see §1** | few | one-shot RC. **MKT 470 nF / 680 nF / 1 µF ×10 each, with 330 K and 470 K ×10**, which is the six-point 109–329 ms sweep §1 sets out; **2.2 µF was never ordered and 150 kΩ is no longer the resistor for this job.** **FIXED 2026-11-03: 330 K / 1 µF, measured 220 ms at 3.3 V** *("Do not fix the value yet — the sweep exists to be run" until then)*. **MOUNTING DECIDED 2026-10-29: 2-pin headers for the bench sweep, then SOLDERED for the build, never a socket in service** — an intermittent `R_ext` fails toward a HOLD, the opposite direction to the photoMOS socket this list accepts; `docs/phase-0-plan.md` has the reasoning under "Two things that bound the firmware-side failures". The caveats below are why the value was measured rather than calculated; only the chosen drive pair and the gate candidate (470 K / 1 µF, 315 ms) were measured. `t_W = 0.7 · R_x · C_x` **characterised at V_CC = 4.5 V** — and this build runs the '221 at **3.3 V**, where the coefficient is not guaranteed; Fairchild's version of the same part documents `PW = R·C` with no 0.7 at all, and part-to-part spread is ±5 %. *(Kept as a retraction: at the 150 kΩ this row used to assume, 1 µF gives **105 ms**, not the ~120 ms a draft stated — 120 ms needs 1.14 µF, or 171 kΩ at 1 µF. The ordered pair starts at 330 K, so neither number is live.)* It was measured on the bench and is the pair closest to the **~250 ms target** (decided 2026-10-31). Minimum R_x ≈ 500 Ω. |

### The LED drive, which this list did not previously cost at all

**AQY212EH needs 5–30 mA recommended (C, 2026; 5–10 in A and B), and is only
guaranteed to operate at 3.0 mA at 25 °C** (typical 1.2 mA is not a design figure; guaranteed off
below 0.4 mA; see the 85 °C note under "Datasheet read" for what the
temperature caveat does to every figure in this section).
<!-- fact:photomos-guarantee-25c 3.0 mA at 25 °C -->
Two consequences:

- **1 kΩ is in stock and is the wrong value.** From 3.3 V it gives
  `(3.3 − 1.14 V_F − 0.1 V_ds) / 1 kΩ ≈ 2 mA` *(V_F 1.2 V until 2026-10-17; the datasheet says 1.14 V typ at 5 mA — conclusion unchanged)* — **above typical, below
  guaranteed**, the worst place to sit: it works on the bench and fails on
  some units. **330 Ω gives ~6 mA nominal**; 680 Ω if you drive the LEDs from 5 V.
- **The '221's supply decides its input threshold.** A 74**HC** input needs
  VIH = 0.7 × VCC, so at 5 V that is 3.5 V against an ESP32's ~3.2 V output —
  it does not reliably meet it. Run the '221 at **3.3 V** (VIH 2.31 V) or buy
  **74HCT221** (VIH fixed at 2.0 V). You cannot do both: HCT is only specified
  at 4.5–5.5 V.
- **A transistor per LED, and the reason is the margin.** A draft said "a 74HC221 at 3.3 V cannot source 3.0 mA, so the
  transistor was needed for the drive current regardless of the test". **That
  is an over-claim** — HC guarantees ±4 mA at 4.5 V and `CD74HC221E` lists
  5.2 mA; at 3.3 V, sourcing 6 mA through ~100 Ω of output impedance costs
  ~0.6 V and still leaves ~4.5 mA, half again over the 3.0 mA guarantee *(at 25 °C — see the 85 °C note under "Datasheet read")*. The
  '221 *can* drive this LED directly; it just cannot do it with the margin the
  5–30 mA recommendation wants (5–10 in the 2011/2005 documents) — **~4.5 mA
  is below the 5 mA floor, and that margin is the transistor's reason.** It
  is a **nominal** margin: at the 25 °C worst-case corner (LED V_F bullet
  under "Datasheet read") the BC547 path is ≈ 4.3 mA, below the floor too.
  *(This said "the sufficient reason is the per-device test, which needs each
  LED on its own path" until 2026-10-29 — true while one '221 channel drove
  both LEDs of a pair; with one channel per photoMOS each LED already has its
  own path.)*
- **Base-emitter resistor, 100 kΩ, in stock.** A draft justified the
  equivalent part with "the board unpowered… a bare gate can drift and turn
  the LED on" — **vacuous**: with the board unpowered there is no 3.3 V on the
  LED's 330 Ω feed either, so nothing conducts. **The real case is one this
  build creates**: pulling the '221 from its socket, which this list makes a
  deliberate third disable, leaves four bases floating **with the rail up**.

### Datasheet read — 2026-10-17

**Documents read (both are Panasonic's own text — A downloaded from a Panasonic host, B a third-party copy; neither is a distributor's paraphrase):**

| | Document | Date / revision | sha256 (first 16) |
|---|---|---|---|
| A | **Panasonic Relay Catalog Part 2: PhotoMOS & Solid State Relays**, `ca_semiconductor1154_en.pdf` from `mediap.industry.panasonic.eu`, 356 pp; AQY21•EH section is printed p.146-149, document id **`ds_x615_en_aqy21eh: 010611J`** | PDF created **2011-10-04** | `8459c7ae3ad528cb` |
| B | **"GU-E PhotoMOS (AQY21•EH)"**, 4-page datasheet, `AQY212EH-Panasonic-datasheet-109895.pdf` from `datasheet.octopart.com` — a **third-party mirror** of a Panasonic datasheet bearing the "Matsushita Electric Works" copyright. | PDF created **2005-03-07**, modified 2005-10-06 | `71c9b77a7bed8328` |
| **C** | **"PhotoMOS GE DIP4 1 Form A" product catalogue**, `semi_eng_ge1a_aqy21_e.pdf`, 19 PDF pages — **pp.1–7 ASCTB126E 202601** (©2026, the per-part catalogue; catalogue page = PDF page − 1), pp.8–19 ASCTB65E 202509 (©2025, general PhotoMOS cautions, bundled); every citation in this repo is to the ASCTB126E pages — **the current per-part document**, downloaded by the operator and read **2026-10-29** | PDF created **2025-12-08**, cover dated 2026.1 | `d329b97293228ccd` |

*(Filenames and hosts in the table are as downloaded on 2026-10-17; the files on disk carry no URL provenance, so they cannot be re-confirmed from the PDFs themselves.)*

**Neither is a current Panasonic datasheet.** A is Panasonic-hosted but a
2011 catalogue; B is a 2005 mirror. `industrial.panasonic.com` refused
the fetch from this machine, so the current per-part datasheet was **not**
read. **It was, on 2026-10-29, as C** — the operator downloaded it. **C
agrees with A and B on every electrical number compared** (operate 1.2 / 3.0
mA, turn-off 0.4 mA min, V_F 1.25 / 1.5 V, R_on 0.85 / 2.5 Ω, leakage 1 µA,
t_on 1 / 4 ms, t_off 0.05 / 1.0 ms, C_iso 0.8 pF), so 2011→2026 changed
nothing in the table. **Two things did change: the recommended LED current is
5–30 mA in C against 5–10 mA in A and B, and C's schematic draws the body
diodes** that A and B omitted. Both noted at their rows below. C is also the
source of the **pin-function table** in `docs/phase-0-plan.md` under
*Topology, per actuated line* — 1 LED anode, 2 cathode, 3/4 output and
interchangeable — which no earlier read had supplied. A and B **agree on every electrical number compared** (ratings, electrical
table, symbol), which is some comfort that nothing changed 2005→2011 — it
says nothing about 2011→now. **They do NOT agree on everything, and a first
version said they did:** plots 8-(2), 1-(2) and 1-(3) are labelled "Current, A"
/ "Load current, A" in A and "mA" in B, so **B carries a unit defect that A
had fixed**. And A's own feature text says "typ. 25 Ω (AQY211EH)" where its
table says 0.25 Ω typ for that part — **a genuine 100× error in A's prose**
(it looks like a corrupted copy of B's sentence with the part number
changed). B's text says "ON resistance of 25 Ω (AQY210EH)", which is **not** an
error: 25 Ω is that part's table *maximum* (18 Ω typ). *(A first version
listed both as prose-versus-table discrepancies; only one is.)* So the
generalisation "prose is less reliable than the tables" rests on **one**
clear defect — and the family sheet's feature paragraphs are written around
the AQY210EH/211EH (a "0.13 A with 5 mA" claim, a "25 Ω" on-resistance), so
**do not lift a figure from them for the AQY212EH.** A search snippet (not the notice itself, unread) mentions a Panasonic dimensional-tolerance unification for DIP4 starting September 2025;
**that touches package drawings, not electricals**, but it is a reason to
re-fetch before the order if anything dimensional ever matters (the 0.3 in
row spacing does).

**Confirmed (datasheet grade):**

| Claim | Datasheet |
|---|---|
| Package / type | DIP 4-pin, 1 Form A, **AC/DC dual use** (A: "AC/DC dual use", "Peak AC, DC"); 6.4 × 4.78 × 3.2 mm |
| Load | **60 V peak AC/DC, 0.55 A continuous, 1.5 A peak (100 ms, DC)** |
| Isolation | **5,000 V AC** I/O; I/O resistance ≥ 1,000 MΩ at 500 V DC; C_iso 0.8 pF typ. *(**Reinforced insulation is Panasonic's own claim, not something this repo can certify.** C (2026, PDF p.7 safety-standards table) cites UL E191218 (UL1577) and BSI CNF802387 (EN62368-1, reinforced insulation, 0.55 A / 60 V) for this part, and its types table (PDF p.2) calls the type "High insulation" rather than "Reinforced"; the certificates themselves remain unread. What the PDFs print: **the type table** lists "Reinforced 5,000 V" (a cell in the "I/O isolation voltage" column) for all five AQY21•EH parts, AQY212EH included; **the feature text** — written for the family, so not specific to this part — says "Reinforced insulation 5,000 V type" (2005 mirror) / "Reinforced insulation of 5,000 V" (2011 catalogue), "more than 0.4 mm internal insulation distance between inputs and outputs", and "conforms to EN41003, EN60950 (reinforced insulation)". What was **not** read is the certification itself: creepage and clearance figures, or any approval report. A 2026-10-17 correction (`2da0742`, same author) said "nothing read supports it" and that the documents say nothing about class; **that was wrong** and overlooked the family sheet's own header. Grade: manufacturer's claim, certification unread. Not load-bearing here: both sides of this barrier are SELV, so it is a 5 V-to-3.3 V separation and not a mains barrier.)* |
| LED operate current | **1.2 mA typ, 3.0 mA max** at I_L = max, **25 °C** |
| LED turn-off current | **0.4 mA min, 1.1 mA typ** — "guaranteed OFF below 0.4 mA" is right |
| LED forward drop | **1.25 V typ, 1.5 V max at I_F = 50 mA; 1.14 V typ at 5 mA** |
| Recommended I_F | **5-10 mA** (A, B) — **5–30 mA in C, January 2026.** 330 Ω's 6.2 mA nominal sits inside both; nothing below moves except the 220 Ω remark under criterion B |
| On-resistance | **0.85 Ω typ, 2.5 Ω max**, at I_F = 5 mA **and I_L = max (550 mA)**, "within 1 s on time" |
| Turn-on / turn-off | **1 ms typ / 4 ms max; 0.05 ms typ / 1.0 ms max** (I_F = 5 mA, I_L = max) |
| Off-state leakage | **1 µA max** at I_F = 0, V_L = max |
| Abs max LED | I_F 50 mA, V_R 5 V |
| Operating temp | −40 to +85 °C |

**Things the datasheet changes or adds:**

- **LED V_F: the 1.2 V assumption is fine**, slightly pessimistic at 25 °C
  (1.14 V). Curve 7 (a sample, headed "All types"; *a first version called it
  a "typical-sample curve", upgrading its grade*) puts V_F at 5 mA between about 1.02 V
  (+85 °C) and 1.22 V (−40 °C). 330 Ω from 3.3 V through a BC547 (V_CE(sat)
  ~0.1 V, an estimate) is **≈ 6.2 mA nominal**; with the rail 5 % low, V_F at
  the 1.5 V (50 mA) ceiling and V_CE 0.2 V it is still **≈ 4.3 mA**. Above 3.0
  mA either way.
- **85 °C note: the 3.0 mA guarantee is a 25 °C figure, and what that means for the
  drive depends on WHICH criterion you hold it to — this paragraph has to say
  so, and a first version did not.** The electrical table is headed "Ambient
  temperature: 25 °C". The operate-current-vs-temperature plot (curve 5,
  headed "Sample: All types" — a sample, not Panasonic's statement of a
  typical unit) rises from ~0.6 mA at −40 °C to **~3.1 mA at +85 °C**. Two
  readings of that, and they disagree:

  | | criterion | what it says about 330 Ω | about 390 Ω |
  |---|---|---|---|
  | **A** | **the plotted curve itself**: 3.1 mA at 85 °C | 5.75 mA at the 85 °C corner — **1.85×**, clears | 4.86 mA — **1.57×**, clears |
  | **B** | **my extrapolation**: the table's 3.0 / 1.2 = 2.5× spread, applied at 85 °C, gives a worst-case unit needing **~7.8 mA** (3.1 × 2.5; plot 5 reads ~1.25 mA at 25 °C against 1.2 typ, so the ratio is at least self-consistent) | **fails** (5.75 < 7.8) | **fails** |

  *(85 °C corner = rail 5 % low, V_F 1.02 V from curve 7, V_CE 0.2 V, resistor
  +1 %. 25 °C worst case = V_F 1.5 V — the 50 mA maximum, deliberately
  conservative — same rail, V_CE and resistor: 330 Ω ≈ 4.3 mA, 390 Ω ≈ 3.6 mA.
  An earlier version quoted 390 Ω's 3.6 mA as "17 % over the 85 °C curve" while
  mixing the 25 °C V_F ceiling with the 85 °C curve, and did not state the
  resistor tolerance.)*

  **Criterion B is an extrapolation of mine, not a datasheet figure, and two
  things in the datasheet lean against holding the design to it**: Panasonic's
  own **recommended I_F is 5–30 mA (C, 2026; 5–10 in A and B) with no temperature qualifier**, and 330 Ω
  puts nominal drive at 6.2 mA inside that range; and the **3.0 mA operate
  spec is measured at I_L = max (550 mA)** whereas this circuit passes
  ~0.1-1 mA, a condition the datasheet gives no operate-current figure for.
  Neither is a proof that B is wrong. **Decision: buy 330 Ω, 1 %** *(against a guarantee of 3.0 mA at 25 °C only)* <!-- fact:led-drive-resistor 330 Ω, 1 % --> <!-- fact:photomos-guarantee-25c 3.0 mA at 25 °C --> — it is the value
  that satisfies A with margin and the datasheet's own recommendation, and it
  costs nothing over 390 Ω. **If B is ever adopted, neither 330 Ω nor 390 Ω is
  enough, and neither is 270 Ω**: it gives 7.0 mA at the 85 °C corner against
  the ~7.8 mA B needs (a first version offered it as an alternative, which it
  is not). Only 220 Ω clears B, at 8.6 mA at the 85 °C corner — and at 25 °C
  nominal it is ~9.4 mA — inside C's 5–30 mA recommended range, so the range
  is no argument against it *(said "close to the top of the 5-10 mA range …
  a judgment call" until 2026-10-29 — true against documents A and B)*; the
  remaining cost is LED stress and supply current, not the range. **The BOM
  row and every drive figure below inherit this
  caveat:**
  - **390 Ω is a fallback only for a box that stays cool** — undefined until
    the box's ambient is measured — not a free substitute.
  - **The "'221 can drive it directly at ~4.5 mA, half again over the 3.0 mA
    guarantee" argument is 25 °C reasoning.** Against curve 5 at 85 °C it is
    ~1.45× (4.5 / 3.1, the 25 °C current over the 85 °C operate current; no
    85 °C corner was computed for the '221 path), not 1.5×, and under
    criterion B it fails.
  - **The 1 kΩ / ~2 mA trap fails even a typical unit at 85 °C** (~2.1 mA
    against 3.1), not only some units at 25 °C.
  - **"Guaranteed OFF below 0.4 mA" is also a 25 °C figure** — plot 6 shows
    ~0.5 mA at −40 °C — but turn-off margin is a leakage question that the
    100 kΩ base-emitter resistor already covers.
  Same "works on the bench, fails in service" family as the 1 kΩ trap.
- **On-resistance is NOT specified at this circuit's current.** 0.85/2.5 Ω is
  at 550 mA. At ~0.1-1 mA the drop is **0.085-0.25 mV at 0.1 mA and 0.85-2.5 mV
  at 1 mA** (typ-to-max, *if* the channel stays ohmic — a first version quoted
  "~1-2.5 mV" for the whole range, which is the 1 mA end only). Plot 8-(2)
  spans ±0.3 V and ±1.5 **A**, so it supports linearity around the origin at
  that scale and says nothing about mA-level behaviour. Immaterial to the 100 Ω
  R45 loop. **The plot's axis is "Current, A" in Panasonic's own 2011 catalogue
  (document A) and "mA" in the 2005 mirror (B): the unit correction is
  Panasonic's, not my inference.** *(A first version called it "my reading, not
  Panasonic's statement", under-grading it, and justified it with a 0.25 Ω part
  — the AQY211EH's curve, not this part's. The AQY212EH's own curve reads about
  0.35 A over 0.25 V, i.e. ~0.7-0.8 Ω, consistent with the 0.85 Ω typ.)*
- **Turn-on up to 4 ms** is far inside the ~250 ms one-shot pulse and a
  non-issue.
- **Body diodes: DRAWN in C, characterised nowhere.** The output schematic is
  two common-source N-MOSFETs; A and B draw no body diode, **C (2026-10-29)
  draws one per FET, opposed, and puts no number on either** — so the plan's
  estimate stands as an estimate. *(This read "NOT specified … neither
  document draws" until C was read.)* See the
  re-graded **"two photoMOS in series per driven line"** bullet in
  `phase-0-plan.md` (under "The failure neither mechanism bounds"), which this
  read settles at "topology datasheet, body diodes drawn (C), uncharacterised"
  and refines.
- **Not settled here:** TLP222A (the plan's alternate) was not read.

**Correction of record:** this row used to say the figures were "Distributor-
listing grade, 2026-10-12 (Distrelec, Farnell, Conrad agree)", and that a
draft had "used it to upgrade the plan's body-diode analysis to 'rests on the
right structure'". The listing figures were **all right**; what the listings
could not supply was the output topology, and they were never going to. One
listing-site oddity worth knowing: search-result text on 2026-10-17 showed
LCSC/JLCPCB printing **850 mΩ** for R_DS(on) and Farnell/Future **2.5 Ω**.
**Those listing pages were not retrieved** — only the search snippets were
read — so that attribution is snippet grade. The numbers themselves match the
datasheet's 0.85 Ω typ / 2.5 Ω max, so the likely explanation is typical vs
maximum of the same 550 mA test.

### Still not costed — CLOSED 2026-10-29

**Nothing is.** The per-device test needs each photoMOS on its **own**
one-shot-bounded drive, a dual '221 gives two channels, so it is **two dual
'221s, four channels, ten bought** — plus a third for the PROPOSED arm-window gate
since 2026-10-30 (footprint reserved), which is not a per-device channel — §7's row and `docs/phase-0-plan.md`
("Costed since 2026-10-29") carry it. *(Until later on 2026-10-29 this
section read: "A second '221 or a different gating scheme is unpriced; the
GPIO budget is not the constraint. Buying three '221s covers it either way."
The commit that settled the count at two retracted "three" at three sites
and left this fourth, under a live heading, in the file CLAUDE.md names as
the one to open before buying anything.)*

These are the parts that let the firmware *trigger* the machine while being
physically incapable of *holding* the line — which matters because holding
>2 s silently reprograms that direction's stored timer.

**NOT the 74HC123**, which this list and CLAUDE.md both used to name. The
'123 is **retriggerable**: a trigger oscillating faster than ~8 Hz — a boot
loop, a brown-out, a floating pin — restarts the pulse before it ends and
holds the output high indefinitely, which is the exact failure the one-shot
exists to prevent. The NE555 has the mirror-image trap (a trigger held low
holds the output high) and needs an RC+diode differentiator. The '221 needs
neither.

A **photoMOS** rather than a bipolar optocoupler: it is a true contact
replacement, bidirectional, with no saturation offset, and its on-resistance
is irrelevant against a press loop of ≥5 kΩ (not against R45's 100 Ω, as this
and the plan both said until 2026-10-12). (CLAUDE.md's "not an optocoupler" warning is about
*sensing*, where milliamps would break the board's own threshold. It does
not apply to the drive path.)

**Scope: drive two lines, sense four.** Brew-by-weight needs 1Cup and 2Cup
only — the board latches, so one pulse starts and a second stops. Steam and
Hot Water double the parts and the failure surface for nothing.

**The design is in `docs/phase-0-plan.md`**, including the harness change:
J2 position 1 (+5 V common) now rides in the loom, which it deliberately did
not before 2026-10-12.

**ORDER THESE WITH THE PERFBOARD.** This block said "don't order them yet,
the trigger path still depends on 0c being built and trusted first" — 0c was
built and proven on 2026-10-08, and the 2026-10-12 build decision fits these
parts in Phase 0 behind open jumpers. The reason not to order expired twice
over.

---

## What is outstanding

Connectors are **in hand**: the crimp set and the XH headers (§1). *(Until
2026-12-06: "the mixed balance-lead pack was €6.99 and should cover J5, J2
and J4, pending the seat check in section 1" — the pack was the
perfboard-era plan.)*

**The PCB arrived 2026-12-05. Outstanding for it: the J3 headers (only for
the measuring run), maybe `XHP-2` housings, three jumper shunts and the H2
nylon hardware; the 3, 4 and 5-pin OUT cables are to be made (the 2-pin
J23 only for the J3 run); and the drawer is to be counted against the
BOM. §1 is normative on what was bought, what has arrived and what
has not.** *(Until 2026-11-26: "ONE ITEM IS OUTSTANDING — the second
balance-lead pack (~€7)", withdrawn in §1.)*

**This line read "NOTHING IS OUTSTANDING AS OF 2026-10-28" until
2026-10-29, pointing at a §1 that said the opposite**, and the commit
that corrected that claim in three other places rewrote §1's header, added
§1's retraction and added the paragraph further down this section on
what remained for the perfboard stage — and did not touch this sentence. It is the branch's own signature
defect, committed inside the correction for it. A pre-push review found
it.

*(Removed 2026-10-30: the price estimate this section carried while the
order was open — its table, its ~€89 total and the paragraphs reconciling
it against the real spend. Only the estimate is gone: §1's order lines
still carry what was paid, and this list stays normative on part numbers
and prices where it states them.)*

**Every SENSE resistor is in hand (2026-10-08).** 8.2 K, 15 K, 100 K,
150 K, 220 K and 1 K are all in stock; the E12 kit is Qty 0 and not needed.
**The actuation values are NOT** — 330 Ω, 330 K and 470 K went on the
2026-10-27 Reichelt order and were received by 2026-11-03. *(This read "every resistor
this project needs is now in hand" from 2026-10-08 (`bd7fd1f`) until
2026-10-29, and from 2026-10-28 it was contradicted by "it is now gated on
DELIVERY" in this same paragraph, written by `1885247` — twenty days apart,
not "the same commit" as a retraction here claimed for a day.)* **The perfboard build was gated on parts from 2026-10-12 until
2026-10-28; it is now gated on DELIVERY.** Everything it needs — the
`CD74HC221E`, photoMOS, BC547s, 330 Ω, XH board headers, sockets and
perfboard — is bought, and §1 says which pieces have landed.

**Note what changed:** 0d was specified as 120 K, which this list claimed was
in stock on 2026-10-07. It was not — the bag held 100 K and 150 K. 0d now
uses **100 K**, which is better here (see CLAUDE.md), and **150 K must not be
substituted at J4** — it fails at −45 mV.

**What remained for the perfboard stage.** What is outstanding is stated
once, at the top of this section; §1 is normative. *(Until 2026-12-06: "The
one outstanding item is stated once" — the balance-lead pack, withdrawn
2026-11-26.)* *(This paragraph
restated it, with its own history, until 2026-10-30.)* It listed what
remained for the **perfboard stage, not the bench**, and the distinction it drew still holds: **the
whole breadboard bench sequence needs none of it**, which is why the
minimum-latching-press-width measurement can be done while the order is in
transit. Of the list it carried, the sleeving was withdrawn (§5), the
30 AWG silicone was superseded by two wires that *were* bought — 24 AWG
solid core and 26 AWG silicone, §1 — the gland and tie mounts were already
in hand, and the pre-crimped kit is **not being bought at all**, a crimp
set having been bought instead (§2). *(This said "Nothing is left to buy"
and called the pre-crimped kit "the one open question" on 2026-10-28, in
the same commit whose §1 made both claims and in which neither was true.)*
*(Earlier versions of this sentence listed different subsets of what
remained.)*

**0d is no longer gated on firmware.** It was, for about an hour: the
counter landed in 0.9.0 (`PulseCounter`, `flowIsr`, `sample_t.inlet_pulses`
written through to SQLite), and this paragraph was rewritten in the very
commit that falsified it — a reader who trusted it would skip the bench
`selftest` and take the first shot's pulse count on faith. What gates 0d now
is the bench run, the J4 refit (read `docs/phase-0-status.md` first: `E01`)
and the calibration weigh-off.

Add calipers (~€15) if you want the connector
question settled by measurement rather than re-derived from photographs.
~~The pre-crimped kit (~€10)~~ **— not bought; a crimp set was bought instead, §2.** The Ascaso `I.4312` harness
(~€15) was the T-pieces' fallback; the PCB's pass-throughs replace the
T-pieces, so it is not needed for the PCB. *(Until 2026-12-06: "remains
contingent, only if a balance lead disappoints".)*
