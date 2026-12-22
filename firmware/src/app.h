// What the files of the sketch share: the objects that hold its state
// (defined in main.cpp, in the order they are constructed, except the held
// shots, which are in shot_writer.cpp), the sense pins, and the functions
// one file calls in another. Not a library interface;
// nothing outside firmware/src/{main,cli,selftest,shot_writer,drive_cmd}.cpp
// includes it.
//
//   main.cpp         the state, the taps and their interrupts, setup(), loop()
//   shot_writer.cpp  a finished shot becomes a record, held until it is safe
//                    to write (invariant 2)
//   cli.cpp          the serial commands
//   selftest.cpp     `selftest`, `pins`, and the flowmeter and switch lines
//                    of `status` (printMachine)
//   drive_cmd.cpp    the bench `drive` command
#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include "scale.h"
#include "detector.h"
#include "spool.h"
#include "net.h"
#include "display.h"
#include "live_display.h"
#include "machine_io.h"
#include "brew_guard.h"
#include "display_watch.h"
#include "pump_run.h"
#include "drive_bench.h"
#include <soc/gpio_reg.h>
#include <esp_timer.h>
#include <driver/gpio.h>

extern const char* FIRMWARE_VERSION;
extern const char* DETECTOR_VERSION;

// ---- pins (docs/reference/board.md) ----------------------------------------
static constexpr uint8_t DISPLAY_CLK_PIN  = 4;
static constexpr uint8_t DISPLAY_DATA_PIN = 5;
static constexpr uint8_t FLOW_PIN = 6;                      // J4 `#`, via 100K + 220K
// Order matches SwitchBank::Line, NOT J2's connector order (J2 runs
// +5V, Steam, 2Cup, 1Cup, Water — note 2Cup sits BEFORE 1Cup).
static constexpr uint8_t SW_PINS[SwitchBank::N_LINES] = { 7, 15, 16, 17 };

// J3 boiler NTC, behind the op-amp follower U8 (hardware/pcb/README.md).
// Not a TAP_PINS entry: it is an analog input and never a digital one.
static constexpr uint8_t NTC_ADC_PIN = 1;
// The ADC's range at the default attenuation (Espressif, ESP32-S3). A cold
// boiler puts the tap above it; such a reading is stored and is not a
// measurement.
static constexpr uint32_t NTC_RANGE_MV = 3100;
static constexpr char NTC_ABOVE_RANGE[] = "  ABOVE THE ADC RANGE (3100 mV): not a valid reading";

struct TapPin { const char* name; uint8_t pin; bool display; char group; };
// Every machine-facing sense pin, once: `pins` prints them, makeTapPinsReadable
// configures them, and the `drive` refusal watches them. A new tap pin goes
// here and nowhere else, so it cannot be printed but missed by the refusal.
// `group` is the connector, which is where `pins` puts its " | " separators.
inline constexpr TapPin TAP_PINS[] = {
  { "flow",  FLOW_PIN,         false, '4' },
  { "1cup",  SW_PINS[0],       false, '2' },
  { "2cup",  SW_PINS[1],       false, '2' },
  { "steam", SW_PINS[2],       false, '2' },
  { "water", SW_PINS[3],       false, '2' },
  { "clk",   DISPLAY_CLK_PIN,  true,  '5' },
  { "data",  DISPLAY_DATA_PIN, true,  '5' },
};

// ---- main.cpp --------------------------------------------------------------
extern ScaleManager scales;
extern ShotDetector detector;
extern Spool spool;
extern Net net;
extern bool raw_stream;
extern bool spool_ok;
extern bool display_on;
extern MachineContextTracker machine_ctx;
extern PulseCounter flow;
extern SwitchBank   switches;
extern bool flow_on, switches_on;
extern bool flow_tap_shot;
extern bool ntc_on;
int16_t ntcNow();
bool machineBusy();
bool pumpSeenRunning();
bool flowGuardIgnored();
bool flowGuardBusy();
void flowGuardForget();
// Appended to a refusal when the flowmeter is why the guard is busy.
static const char* const FLOW_BUSY_HINT =
    ". The flowmeter counted in the last 5 s; if J4 is unplugged it counts by itself: 'flow off force'";
extern uint32_t flow_last_ms;
extern PulseLog pulse_log;
extern bool flow_ever;
extern volatile uint32_t flow_dropped;
extern EdgeLevels edge_levels;
extern uint32_t sw_max_gap;

void displaySetEnabled(bool on);
void printDisplay(Stream& out);
void flowSetEnabled(bool on);
void switchesSetEnabled(bool on);
void pollFlow();
void noteLoopBlocked();
bool isAllDigits(const String& v);

// ---- selftest.cpp ----------------------------------------------------------
void runSelfTest(Stream& out, uint32_t pulses, uint32_t hz);
void makeTapPinsReadable();
void printPinLevels(Stream& out);
void printPins(Stream& out);
void printMachine(Stream& out);

// ---- shot_writer.cpp -------------------------------------------------------
static constexpr int HOLD_SLOTS = 2;
struct HeldShot {
  sample_t*      samples = nullptr;   // MAX_SAMPLES, PSRAM (setup())
  bool           used = false;
  uint32_t       at = 0;
  ShotResult     r;
  MachineContext mc;
  bool           flow_tap = false;
  TargetRecord   target;
  String         mac;
  uint32_t       retry_at = 0;        // after a failed write: not before this
  bool           failing = false;     // a write failed; logged once
};
extern HeldShot held_shots[HOLD_SLOTS];
const char* stateName(ShotState s);
int writeAllHeld(const char* why);
void serviceHeldShots(bool quiet);
void handleShotComplete(const ShotResult& r);
void spoolFakeShot(Stream& out);

// ---- drive_cmd.cpp ---------------------------------------------------------
void driveRelease(int no_pd_pin = -1);
void runDrive(Stream& out, const String& arg);
void runPress(Stream& out, const String& arg);
void runDrivetest(Stream& out, const String& arg);
void drivetestTick();
bool drivetestActive();    // `target` must not press
bool drivetestRunning();   // other commands are refused
bool pressRecent(uint32_t now_ms);
const char* pressBlocked(uint32_t now_ms);   // nullptr = a press may go ahead
namespace press { enum class Verdict : uint8_t; }
// `*held_out`: true after a fault with a relay shorted or a lever line high,
// or a refusal with a lever line high; false otherwise.
bool pressLever(int line, Stream& out, press::Verdict* v, bool* held_out = nullptr);
#include "stop_at_weight.h"
extern saw::Config saw_cfg;
// What `target` did on the shot in progress (or the last one): main.cpp
// fills it, the shot's record carries it (format v7, the source v8).
extern TargetRecord saw_rec;
void runTarget(Stream& out, const String& arg);
void printTarget(Stream& out);
void sampleSwitches();
bool displayFresh();
bool displayFrameWithin(uint32_t us);

// ---- cli.cpp ---------------------------------------------------------------
void pollSerial(Stream& in);
