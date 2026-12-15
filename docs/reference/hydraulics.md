# Hydraulics

What is known about the Ascaso Dream PID's water circuit. It is not much:
the inlet side has been traced, and the pressure-gauge branch has been
looked at closely. **There is no survey of the whole circuit.** Do not treat
anything not listed here as known.

The logger does not touch the water circuit. Every tap it fits is a resistor
on a logic line. **Whether the project's first invariant (nothing actuates
the machine but `press`) covers plumbing is undecided**: it was written about electrical
taps. A tee, a leak or added dead volume all change what the machine does,
so treat any plumbing change as a decision of its own.

Grades: **measured**, **catalogue** (Ascaso's own Dream PID parts diagram),
**observed**, **inferred**, **assumed**, **unresolved**.

---

## Inlet side

Traced 2026-10-09 (observed):

```
tank ── T ── flowmeter ── pump
        │
        └── over-pressure valve (relief returns here, upstream of the meter)
```

- The flowmeter (`I.2560`) sits between the tank and the pump, on the
  suction side, as its datasheet intends. See
  [`flowmeter-j4.md`](flowmeter-j4.md).
- The over-pressure valve is `I.2821`. Its relief leg returns to the T
  upstream of the flowmeter, so water it relieves passes the meter again.
  It is adjustable, and read at 11 bar at full flow on 2026-10-19 and a
  little over 10 bar on 2026-12-09; the
  details and what follows from them are in
  [`flowmeter-j4.md`](flowmeter-j4.md#the-over-pressure-valve).
- The pump is a vibratory pump on 50 Hz mains (observed).
- Where the over-pressure valve's pressure side connects is not traced.
- Where a hot-water draw (the second lever, up) branches off is not traced.
  It runs the pump, moves the flowmeter, and the water leaves at the steam
  valve (observed).

---

## Parts

From Ascaso's parts diagram (catalogue), except the last two rows:

| Part | Catalogue name | What it is |
|---|---|---|
| `I.4220` | MANOMETRO DREAM/STEEL | the gauge, 0 to 16 bar |
| `I.4238` | SOPORTE MANOMETRO DREAM PID | the gauge bracket |
| `I.4234` | RACOR CONEXION INTER.-MAN. M6-1/8 | fitting from thermoblock to gauge |
| `I.3934` | RACOR T 1/8 H-H-M | 1/8 tee, female-female-male |
| `I...90` | RACOR CODO MACHO 1/8 LATON | brass 1/8 male elbow |
| `I..259` / `I..706` | ELECTROV. 3 VIAS 1/8-1/8 0-15BAR | 3-way solenoid |
| `I.2237` / `I.2238` | CJTO INTERCAMBIADOR INOX | the thermoblock |
| `I.2821` | (source of the number not recorded) | over-pressure valve |
| `I.2560` | (from vendor listings) | flowmeter (Digmesa FHKSC) |

**Every fitting listed is 1/8**, the solenoid included; the one other
thread is the M6 end of `I.4234`.

---

## The gauge branch

- **`I.4234` is M6 at the thermoblock and G1/8 at the gauge.** So the
  thermoblock has an **M6 female** gauge port.
  - The G1/8 end is measured: 9.55 mm over the thread (calipers,
    2026-10-05). That is inside G1/8's tolerance (minimum about 9.51 mm)
    and below M10×1's minimum (about 9.79 mm). The thread is parallel, so
    it is not 1/8 NPT.
  - The M6 end is not measured. It is the catalogue designation, and the
    proportions in photos agree.
    **The pitch (M6×1.0) is assumed.**
  - Which end goes where is observed on the part, not checked
    independently. The catalogue name lists the threads in the same order
    (thermoblock, then gauge).
- **The gauge end cannot be teed** (observed 2026-10-05). The brass thread on the
  back of the gauge is clamped to the bracket by a steel hex nut and only holds
  the gauge. Pressure arrives through a thin copper capillary soldered in at the
  base of that thread. Anything that wants pressure has to connect at
  `I.4234`.
- The capillary is about 10 cm long (measured) and ends in a compression
  nut with a separate conical olive (Ascaso's product photo of `I.4220`).
  The joint can be re-made, and the gauge comes off as one assembly. Keep
  it with its olive and the M6 seal and the machine can go back to stock.
- **The circuit is rigid stainless tube with compression fittings** (observed, in the
  areas photographed). Opening a joint means a new olive and possibly a
  re-cut tube end.
- **There are no spare ports** in the areas photographed.

M6 is also said to be the pressure-port thread on E61 group heads, which
would make E61 gauge adapters the place to look for a fitting. The only
source is a sensor vendor's compatibility list, and it gives no pitch. Do
not buy an adapter on that without checking pitch and seat form.

---

## Not known

- Whether the M6 thread is ×1.0.
- What seals the M6 at the thermoblock. A parallel M6 thread does not seal
  on its threads, so there is a washer or seal; note what it is before it
  gets lost. PTFE tape is not a substitute.
- Whether the G1/8 male end of `I.4234` has a cone seat for the olive. That
  decides whether a plain G1/8 female fitting can seal on it.
- Where the tee `I.3934` sits.
- The diameter of the gauge's bezel hole.
- Everything downstream of the pump other than the gauge branch: the route
  through the thermoblock, the 3-way solenoid's connections, the hot-water
  and steam path.
