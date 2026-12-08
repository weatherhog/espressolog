#pragma once
// A stand-in for the Arduino core, for the host tests of code that cannot
// be made pure: spool.cpp reads and writes files. It has what spool.cpp
// uses and nothing else: String::substring does not swap reversed bounds
// and one printf is cut at 511 characters, which the real ones are not. The file system is in LittleFS.h.
//
// Everything a test steers is in namespace host: the two clocks, the
// boot's random number, and the file system's faults.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/time.h>
#include <time.h>

namespace host {
inline uint32_t millis_now = 0;
// The wall clock gettimeofday() reports. spool.cpp takes anything up to
// 1600000000 s as a clock that was never set.
inline struct timeval wall = {0, 0};
inline uint32_t random_value = 0;
inline int wall_clock(struct timeval* tv) { *tv = wall; return 0; }
}  // namespace host

inline uint32_t millis() { return host::millis_now; }

// spool.cpp calls gettimeofday(&tv, nullptr). <sys/time.h> is included
// above, so its own declaration is already past when this takes the name.
#define gettimeofday(tv, tz) host::wall_clock(tv)

// glibc has strlcpy from 2.38, macOS and the ESP32's newlib always.
#if defined(__GLIBC__)
#if !__GLIBC_PREREQ(2, 38)
static inline size_t strlcpy(char* dst, const char* src, size_t n) {
  size_t len = strlen(src);
  if (n) {
    size_t c = len < n - 1 ? len : n - 1;
    memcpy(dst, src, c);
    dst[c] = 0;
  }
  return len;
}
#endif
#endif

class String {
public:
  String() {}
  String(const char* c) : s(c ? c : "") {}
  size_t length() const { return s.size(); }
  const char* c_str() const { return s.c_str(); }
  bool startsWith(const char* prefix) const { return s.rfind(prefix, 0) == 0; }
  // Arduino's substring(from, to): `to` is exclusive and both are clamped.
  String substring(size_t from, size_t to) const {
    if (to > s.size()) to = s.size();
    if (from >= to) return String();
    return String(s.substr(from, to - from).c_str());
  }
  friend String operator+(const String& a, const String& b) {
    return String((a.s + b.s).c_str());
  }
  friend String operator+(const String& a, const char* b) {
    return String((a.s + b).c_str());
  }
  bool operator==(const char* c) const { return s == c; }
  bool operator!=(const char* c) const { return s != c; }

private:
  std::string s;
};

// Collects what was printed, so a test can read it back.
class Stream {
public:
  std::string text;
  __attribute__((format(printf, 2, 3))) void printf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    text += line;
  }
  void println(const char* c) { text += c; text += "\r\n"; }   // as Print::println
};

inline Stream Serial;
