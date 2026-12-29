# Safety

What can go wrong when a logger is attached to an Ascaso Dream PID, and the
rules that keep it from happening. Read it before
[building the board](hardware.md).

The logger listens, and presses a brew lever in three cases only: `press`
and `drivetest`, typed by a person at the machine, and the stop press of
`target` ([the levers](#the-levers)). **Otherwise it must never change what the
machine does**: nothing else it adds drives a machine signal, and nothing
else joins two machine signals except through a high-impedance divider to
ground. Every tap is a resistor divider on a logic line. Four fits of a tap have
disturbed the machine all the same, each through a mistake in fitting; they
are listed under [What has gone wrong](#what-has-gone-wrong).

---

## Mains

- The machine's main board carries mains: the pump triac, the heater and
  the solenoid drive are on it. **Unplug the machine before opening it**
  and before touching any connector. Its 9-pin connector J1 carries mains
  and the loads: never touch it. (The PCB's own J1 is the devkit header
  and has nothing to do with it.)
- **Never probe the machine's board while it is powered.** Every
  measurement in this repository that needs the machine on is taken at a
  plug in the low-voltage harness or on the logger board.
- The three connectors the logger uses (J2, J4, J5) carry 5 V logic from an
  isolated supply on the machine's board (IRM-03-5, 3 W). None is mains.
  J3, the boiler sensor, reads 0 V on one pin and 1.86 to 3.18 V on the
  other (measured); which rail feeds it is not measured.
- The logger lives outside the machine. Inside is hot and damp.

## Power and ground

The logger's ground is the machine's logic ground: they are joined through
J5 and J4. That is safe only because both supplies are isolated.

- **Power the ESP32 from its own USB charger. Never from the machine.**
- **Never connect an earthed computer while the board is connected to the
  machine.** A desktop, or a laptop on an earthed charger, has its USB
  ground on earth, and the cable would tie the machine's isolated logic
  ground to it. A laptop on battery may be used for the serial console, on
  the devkit's native USB port. A charger with an earthed output does the
  same as an earthed computer; the ordinary two-pin kind does not.
- **To reflash:** machine off, then the OUT cables off the machine (on a
  [branch fit](hardware.md#fitted-as-a-branch-board), the branch plugs off
  the board). With J3 run through the board, see
  [the boiler sensor](#the-boiler-sensor) before the machine is switched
  on again.
- A charger without an earth pin leaves the logger's ground, and with it
  the machine's logic ground, floating at a fraction of mains voltage
  through its interference capacitor, with a very small current available.
  That is normal for such chargers. It means isolated, not quiet: a meter
  or a hand between that ground and earth sees it.

## The two lines nothing may touch

<!-- fact:j4-plus-readonly read-only, through a high-impedance meter, and nothing else|nothing that sources or sinks current|never power the ESP32 from it|3 W IRM-03-5 -->
> **J4's `+` is read-only, through a high-impedance meter, and nothing
> else.** Nothing with an input clamp, so no analyser, no GPIO, no divider,
> **and nothing that sources or sinks current: never power the ESP32 from
> it, never feed it from another supply, never hang a pull-up on it.** It is
> the machine's own sensor rail off a 3 W IRM-03-5.

This is a second statement of the rule in [`CLAUDE.md`](../../CLAUDE.md),
on purpose. A 20 MΩ multimeter on `+` is fine. On the PCB, `+` crosses the
board as a track between two header pins and connects to nothing.

**J5's `Disp-P4` must never be loaded or driven.** It is a third line
between the display and the machine's processor, it carries signals in both
directions, and what loading it does is not known
([display bus](../reference/display-bus.md#what-disp-p4-is)). No resistor,
no shunt, no analyser channel. On the PCB it crosses the board like `+`.

## The levers

- **A lever line held high for about 2 s reprograms the machine**: the
  run made during the hold becomes the stored program. A short press starts or stops the
  pump. There is no way to stop the machine by opening a lever line
  ([lever switches](../reference/switches-j2.md#how-the-machine-reacts)).
- So anything that connects J2's position 1 (+5 V) to one of the four
  lever lines is a press, and if it stays, a reprogram.
- **The drive stage on the board can make that connection**, which is its
  purpose. Jumpers in series with its outputs, JP1 and JP2, decide
  whether it can:
  - JP2 stays fitted, with JP3, since the `press` test passed on the
    machine: the owner's decision, so the logger can stop 2Cup shots, the
    lever every shot is pulled on. **With JP2 fitted the board can press
    2Cup at any time the machine is on**, and a shorted relay pair or a
    bridge across it starts a cycle and reprograms 2Cup. JP1 (1Cup, used
    for backflush cleaning) stays open; fitting it later is a decision of
    its own ([drive](../reference/drive.md#jumpers)). No spare
    shunt is kept in the box.
  - Open means visibly open. A solder bridge between the posts, a dropped
    washer or a shunt fitted by mistake closes one. Check them by eye and
    by meter ([metering, step 0](hardware.md#metering-before-the-first-fit)).
  - JP3, the supply of the relay LEDs, is fitted with JP2, and otherwise
    only for the bench test and a `press` test.
  - Cutting a control input is not a substitute. A shorted relay conducts
    whatever its input does, so only the jumper in series with the output
    counts ([drive](../reference/drive.md#jumpers)).
- With the jumpers fitted, several failures would hold a lever line and
  nothing stops them ([drive](../reference/drive.md#not-mitigated)). JP2
  stays fitted by decision; JP1 is fitted only for a `press` test, with a
  person at the machine.
- **With a target set, do not stop a 2Cup shot at the lever**: if the
  logger has stopped it already, the press starts a new cycle
  ([drive](../reference/drive.md#stopping-at-a-target-weight-target)). And
  the 2Cup program must end at least 6 g above the target <!-- fact:target-margin@1 6 g -->.
  If the display's shot timer is still running, its tenths changing, 3 s
  after the cup passed the target, stop it at the lever; a number that
  stays put has stopped (it is shown for about 5 s after the pump stops).
  Never judge by the weight: the cup keeps filling for seconds after the
  pump stops, and a press on a stopped pump starts a new cycle. Test
  `target` with coffee: at empty-basket flow 6 g is not enough margin.
- The front buttons have the same kind of hazard for anything that would
  ever press them: holding the right-hand one alone for 3 s is a factory
  reset. Nothing on this board touches them.

## The cables are not protected

No jumper and no resistor protects against a fault in the cables between
the machine and the board.

- **+5 V travels in the J2 cable beside the four lever lines.** A whisker
  at a crimp, a chafed wire or a solder bridge from it to a line starts a
  cycle, and reprograms the machine if it lasts. In the housing it sits
  2.5 mm from the steam line: crimp it with no stray strands, inspect that
  cavity, and keep the conductor apart from the others along the cable.
- **A loose conductor in the J2 cable makes a press vanish.** With the
  2Cup line open between the board and the machine, the tap still reads
  the press and the logger records the shot as stopped, while the pump
  runs on to the end of the program. It has happened, put down to a loose crimp (inferred)
  ([drive](../reference/drive.md#drivetest-on-the-machine)). Tug each
  crimp, and meter each conductor while flexing the cable.
- **Every cable carries the machine's raw lines.** The series resistors are
  on the board, so a wire chafed to ground or to its neighbour is a short
  directly on a machine line: the flowmeter signal held low is an `E01`
  fault, a display-bus line shorted is a blank display. This is a known,
  accepted cost of putting all resistors on the board. Sleeve the cables
  where they pass an edge, and route them with the machine's own loom.
- **A mirrored cable is the likeliest mistake**, and the correct plug looks
  mirrored beside the machine's. On J4 it puts the flowmeter signal on
  ground; on J5 it puts ground on `Disp-P4`. Wire colour proves nothing.
  **Meter every cable before it touches the machine**
  ([metering](hardware.md#metering-before-the-first-fit)).
- **An open conductor in the J23 cable, or an unseated NTC plug, is an
  open boiler sensor** ([below](#the-boiler-sensor)).
- The four connectors have different pin counts, and a smaller harness plug
  does not seat in a larger header. Whether a hand-made cable can be forced
  into a wrong header has not been tried.

## The boiler sensor

J3 is the temperature sensor the machine regulates the boiler on. An open
or resistive connection reads as a cold boiler and keeps the heater on:
**with J3 unplugged the machine reports no fault and heats until its
thermal cutout opens** (observed once, by accident; how long it took and
how the cutout was reset are not recorded).

The board has headers for J3 and a tap. On the one board built the tap is
fitted and J3 runs through the board.

- **The NTC plug leaves the machine's own J3 only by the procedure in the
  [PCB README](../../hardware/pcb/README.md#the-j3-ntc-tap)**, which meters
  the closed loop before power.
- **Whenever the board comes off the machine, or the J23 cable or the NTC
  plug comes off the board, the NTC plug goes back on the machine's own J3
  before the machine is switched on**: for a reflash, a bench run, or a
  coffee while the board is away.
- Machine unplugged for every J3 plug change, like every other plug.
- Stay at the machine and watch the display on every first heat-up after a
  J3 plug was moved.

## Soldering

- **The devkit's 5 V pin is beside a ground pin** (positions 21 and 22 of
  the signal column). A bridge shorts the USB supply. Nothing connects to
  either.
- **The jumper posts** are 0.84 mm apart.
- **XH header pins** are 0.8 mm apart, and each bridge joins two machine
  lines. The effects are tabled under
  [inspection](hardware.md#inspection).
- Some single solder bridges around the one-shots and the LED drivers arm
  the drive stage or light a relay and cannot be found by a static check
  ([drive](../reference/drive.md#solder-bridges)). They cannot reach the
  machine while JP1 and JP2 are open; with JP2 fitted, as in service, the
  2Cup channel's bridges reach it on a press. With JP3 fitted, the
  R7 pad 1 to R40 pad 2 bridge is a Steam press.

## In use

- **Do not reflash, reset or reboot the board during a shot.** The shot is
  lost. Opening the UART bridge's serial port resets the board; the native
  USB port does not.
- **Do not plug or unplug the harness plugs or OUT cables while the
  machine is on.** A precaution, not a tested limit: replugging the display
  data wire has marked a shot as "setpoint touched", the machine is
  reported not to run without its display, a flowmeter line pulled
  during a cycle is the `E01` fault, and an open J3 is a boiler heated
  without regulation. The USB cable is not meant.
- **`selftest` drives a pin.** While JP1 and JP2 are open it is the only
  firmware command that can put a signal on a machine line, through JP4.
  With one of them and JP3 fitted, `press`, `drivetest` and the stop
  press of `target` are others, and so are the
  bench `drive fire` and `drive direct`, which are not for a board on the
  machine.
  JP4 is fitted only for that run, with the machine off and the J24 OUT
  cable off the machine, and comes off again afterwards
  ([hardware](hardware.md#first-power)).
- **Never enable an internal pull-up or pull-down on a tap pin**, in
  firmware or by experiment. It changes the divider.
- **With the ESP32 unpowered and the machine on**, the taps still load the
  machine's lines, the display bus most of all. What the display does then
  has not been observed ([hardware](hardware.md#what-the-board-does)).
- The firmware avoids writing to flash while the pump runs, and it knows
  the pump runs only through the display and switch taps. Keep both
  enabled ([lever switches](../reference/switches-j2.md#the-brew-guard)).

## Water

The logger does not touch the water circuit, and nothing here covers
plumbing. A tee, a leak or added volume changes what the machine does.
Treat any change to the plumbing as a decision of its own
([hydraulics](../reference/hydraulics.md)).

---

## What has gone wrong

| Date | What was fitted | What the machine did | Cause |
|---|---|---|---|
| 2026-10-03 | a logic analyser on J4, two channels | `E01` during a 2Cup cycle | not established: which conductors were probed and through what was not written down. A probe on `+` is the leading explanation |
| 2026-11-13 | the flowmeter branch of the prototype | `E01`, a flush overran | a mirrored plug put the flowmeter signal on ground. It had been checked by wire colour |
| 2026-11-13 | the display branch of the prototype | the display stayed blank | not recorded. A second fit after re-checking the wiring worked |
| 2026-12-14 | the prototype's flowmeter branch plug, moved to the PCB | `E01` on the first flush | the plug that was right on the prototype, unchanged: a plug pinned for the prototype's header is mirrored on the PCB's. It was not metered before power |

In each case removing or correcting the tap, and a power cycle, restored
the machine, and nothing is known to have been damaged. The
first two and the fourth are described in
[flowmeter](../reference/flowmeter-j4.md#e01-incidents), the third in
[display bus](../reference/display-bus.md#tapping-it).

What they have in common:

- **Meter before fitting**, pin by pin, by resistance.
- **Write down what is fitted before powering it.**
- **Watch the machine through the first cycle after any change**, and go
  back to the original plugs at the first oddity.
