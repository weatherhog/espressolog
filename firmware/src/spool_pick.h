#pragma once
#include <stddef.h>

// Which spooled file uploads next. Pure logic, no LittleFS: spool.cpp walks
// the directory, this makes the choice (test/host/spool_pick_test.cpp).
//
// Directories are skipped. The quarantine directory /spool/bad lies inside
// /spool, and "bad" sorts before "s-" and "w-": a picker that considered it
// would return it for ever and wedge the queue, and every later shot would
// stay on flash (invariant 6).
//
// It takes entries one at a time, so a walk has no cap on how many it can
// consider; a cap would change which file uploads next on a full spool.
//
// A name of MAX_NAME characters or more is skipped too. No record this spool
// writes is that long, and Spool::pendingCount() counts through this same
// object, so the pick and the count agree about such a file.
class OldestPicker {
public:
  // From the format string that writes the names, spool.cpp's
  // "%s/%c-%08lx-%04lu.bin": the basename is 19 characters
  // ("s-feed0001-0001.bin") and 25 at a full uint32_t sequence number
  // ("s-feed0001-4294967295.bin"). Do not tighten this below 26: a record
  // whose name does not fit is never picked and never uploads. Test 7 pins
  // the real lengths.
  static constexpr size_t MAX_NAME = 32;

  // Offer one directory entry. Directories are skipped.
  void consider(const char* name, bool is_dir);

  bool        have() const { return has_best; }
  const char* best() const { return best_name; }   // valid only while have()
  size_t      records() const { return n_records; }

private:
  char   best_name[MAX_NAME] = {};
  bool   has_best  = false;
  size_t n_records = 0;
};
