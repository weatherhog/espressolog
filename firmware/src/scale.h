#pragma once
#include "detector.h"   // SCALE_QUIET_MS, checked against STALE_MS
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <memory>
#include <atomic>

class RemoteScales;
class RemoteScalesScanner;

enum class ScaleRole : uint8_t { YIELD = 0, DOSE = 1 };

// Queue element, producer (NimBLE host task) → consumer (loop()). The BLE
// callback only converts g to mg, stamps millis() and enqueues: a stamp at
// arrival makes the consumer tolerant of latency, and no detector or flash
// work runs on the BLE stack's task.
struct ScaleSample {
  uint32_t t_ms;
  int32_t  weight_mg;
  uint8_t  role;
};

// Manager for two Bookoo scales around the vendored remote_scales library:
// one slot per role, each role bound to a MAC in NVS, reconnect with
// backoff. The scale sleeps after about 9 min idle (measured), so
// reconnecting is the normal case, not an error.
class ScaleManager {
public:
  enum class SlotState : uint8_t { UNBOUND, SCANNING, CONNECTING, CONNECTED, LOST };

  ScaleManager();
  ~ScaleManager();   // out-of-line: unique_ptr<RemoteScales> needs the full type

  void begin(QueueHandle_t out_queue);
  void tick(uint32_t now_ms);
  bool connected(ScaleRole role) const;
  bool tare(ScaleRole role);
  SlotState slotState(ScaleRole role) const;
  String slotMac(ScaleRole role) const;
  void setVerbose(bool on) { verbose = on; }

  // CLI support: list Bookoos the scanner currently sees, and bind a role
  // to a MAC ("last" = most recently discovered). Binding persists to NVS
  // and enables the slot immediately.
  void listDiscovered(Stream& out);
  bool assign(ScaleRole role, const String& mac_or_last, Stream& out);

private:
  struct Slot {
    ScaleRole role;
    bool enabled = false;
    String bound_mac;                       // lowercase aa:bb:.. ; empty = unbound
    SlotState state = SlotState::UNBOUND;
    std::unique_ptr<RemoteScales> dev;
    volatile uint32_t last_sample_ms = 0;   // written from the BLE task
    uint32_t next_retry_ms = 0;
    uint32_t backoff_ms = 1000;        // between failed connects
    uint32_t link_backoff_ms = 1000;   // after a link that delivered no weight
    uint32_t flap_backoff_ms = 1000;   // after a link that did (capped low)
    // CONNECTING runs in connectTask, not loop(): `dev` belongs to that task
    // until `connect_result` leaves PENDING (release/acquire), and loop()
    // must not touch it before.
    std::atomic<uint8_t> connect_result{0};   // ConnectResult
    uint32_t connect_started_ms = 0;
    bool     connect_slow_logged = false;
    uint32_t connected_at_ms = 0;
  };
  enum ConnectResult : uint8_t { CONNECT_IDLE = 0, CONNECT_PENDING, CONNECT_OK, CONNECT_FAIL };

  static constexpr uint32_t STALE_MS      = 3000;
  // The shot detector ends a shot when the yield scale is quiet this long
  // (ShotDetector::tick()). The two limits must be equal: a detector limit
  // shorter than the link's own give-up time ends normal shots on routine
  // BLE gaps.
  static_assert(STALE_MS == ShotDetector::SCALE_QUIET_MS,
                "ShotDetector::SCALE_QUIET_MS must equal ScaleManager::STALE_MS");
  static constexpr uint32_t BACKOFF_MIN_MS = 1000;
  static constexpr uint32_t BACKOFF_MAX_MS = 30000;
  static constexpr uint32_t FLAP_BACKOFF_MAX_MS = 4000;
  static constexpr uint32_t LONG_LINK_MS        = 10000;
  // NimBLE's own connect timeout is 30 s and its service discovery waits
  // without one; past this, say so — a hung connect blocks the other slot.
  static constexpr uint32_t CONNECT_SLOW_MS = 45000;

  Slot slots[2];
  QueueHandle_t queue = nullptr;
  RemoteScalesScanner* scanner = nullptr;
  bool verbose = false;

  void tickSlot(Slot& s, uint32_t now);
  void dropConnection(Slot& s, uint32_t now, const char* why);
  bool startConnect(Slot& s, uint32_t now);
  void updateScanState();
  bool anyConnecting() const;

  // The blocking BLE connect runs in its own task, off loop(). Inline it
  // stalled loop() about 1.8 s per attempt, and with one scale absent the
  // retries came every few seconds: lever presses fell inside the stalls
  // and were missed, and the brew guard, which needs them, missed them too
  // (invariant 2). The retry backoff grows to 30 s across links that
  // delivered no weight and only to 4 s across links that did
  // (dropConnection()).
  QueueHandle_t connect_queue = nullptr;
  static void connectTask(void* arg);

  static ScaleManager* self;                // for the C-style lib callbacks
  static void onWeightYield(float grams);
  static void onWeightDose(float grams);
  static void onLog(std::string msg);
  void enqueue(ScaleRole role, float grams);
};
