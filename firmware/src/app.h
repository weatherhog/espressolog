// What the files of the sketch share: the objects that hold its state
// (defined in main.cpp, in the order they are constructed), the pins, and
// the functions one file calls in another. Not a library interface;
// nothing outside firmware/src/{main,cli,selftest,shot_writer,drive_cmd}.cpp
// includes it.
//
//   main.cpp         the state, the taps and their interrupts, setup(), loop()
//   shot_writer.cpp  a finished shot becomes a record, held until it is safe
//                    to write (invariant 2)
//   cli.cpp          the serial commands
//   selftest.cpp     `selftest`, `pins`, `machine`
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
extern uint32_t flow_last_ms;
extern PulseLog pulse_log;
extern bool flow_ever;
extern volatile uint32_t flow_dropped;
extern uint32_t sw_last_poll, sw_max_gap;

void displaySetEnabled(bool on);
void printDisplay(Stream& out);
void flowSetEnabled(bool on);
void switchesSetEnabled(bool on);
void pollFlow();
void noteLoopBlocked();
bool isAllDigits(const String& v);

// ---- selftest.cpp ----------------------------------------------------------
struct TapPin { const char* name; uint8_t pin; bool display; char group; };
static constexpr size_t TAP_PIN_COUNT = 7;
extern const TapPin TAP_PINS[TAP_PIN_COUNT];
void runSelfTest(Stream& out, uint32_t pulses, uint32_t hz);
void makeTapPinsReadable();
void printPinLevels(Stream& out);
void printPins(Stream& out);
void printMachine(Stream& out);

// ---- shot_writer.cpp -------------------------------------------------------
static constexpr uint32_t HOLD_MAX_MS       = 5UL * 60 * 1000;
static constexpr uint32_t HOLD_MAX_ARMED_MS = 30UL * 60 * 1000;
static constexpr uint32_t HOLD_RETRY_MS     = 30UL * 1000;
static constexpr int HOLD_SLOTS = 2;
struct HeldShot {
  sample_t*      samples = nullptr;   // MAX_SAMPLES, PSRAM (setup())
  bool           used = false;
  uint32_t       at = 0;
  ShotResult     r;
  MachineContext mc;
  bool           flow_tap = false;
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

// ---- cli.cpp ---------------------------------------------------------------
void pollSerial(Stream& in);
