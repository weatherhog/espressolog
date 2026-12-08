#pragma once
// An in-memory file system with the part of the Arduino LittleFS interface
// that spool.cpp uses. What it copies from the real one:
//   - open(path, "w") creates or empties a file and fails when the parent
//     directory does not exist;
//   - open(path) on a directory gives a handle whose openNextFile() walks
//     the entries directly inside it, and name() is the basename;
//   - mkdir fails on a path that exists or whose parent does not;
//   - a File that failed to open is false.
// These are taken from reading the arduino-esp32 core, not measured on the
// board. What it does not copy:
//   - usedBytes() is whatever the test sets, because the real figure counts
//     flash blocks and metadata;
//   - the walk order is sorted by name where the real one promises no order
//     (host::fs.reverse turns it round, which is enough to show a caller
//     does not lean on it);
//   - a full flash shows as a short write() here. The real stack buffers,
//     so it may report the failure only when the file is closed, and
//     close() returns nothing: a test passing here does not show that
//     spool.cpp notices a full flash on the board;
//   - every mode but "w" opens for reading.
#include <map>
#include <memory>
#include <set>
#include <vector>
#include "Arduino.h"

namespace host {
struct Fs {
  std::map<std::string, std::string> files;   // full path -> contents
  std::set<std::string> dirs;
  size_t used = 0;
  size_t total = 1000;
  bool reverse = false;
  // Faults.
  bool fail_mkdir = false;
  bool fail_open_for_write = false;
  // How many more bytes write() accepts; the rest of a write is dropped,
  // as on a full flash.
  size_t write_budget = SIZE_MAX;

  void reset() { *this = Fs(); }
  static std::string parent(const std::string& path) {
    size_t slash = path.rfind('/');
    return slash == 0 || slash == std::string::npos ? "/" : path.substr(0, slash);
  }
  static std::string base(const std::string& path) {
    return path.substr(path.rfind('/') + 1);
  }
  bool isDir(const std::string& path) const { return path == "/" || dirs.count(path); }
};
inline Fs fs;
}  // namespace host

class File {
public:
  File() {}
  explicit operator bool() const { return open_; }
  bool isDirectory() const { return open_ && dir_; }
  const char* name() const { return name_.c_str(); }
  size_t size() const {
    auto it = host::fs.files.find(path_);
    return it == host::fs.files.end() ? 0 : it->second.size();
  }
  File openNextFile() {
    if (!open_ || !dir_ || next_ >= entries_.size()) return File();
    return at(entries_[next_++], "r");
  }
  size_t write(const uint8_t* buf, size_t n) {
    if (!open_ || dir_ || !writable_) return 0;
    if (n > host::fs.write_budget) n = host::fs.write_budget;
    host::fs.write_budget -= n;
    host::fs.files[path_].append((const char*)buf, n);
    return n;
  }
  size_t read(uint8_t* buf, size_t n) {
    if (!open_ || dir_) return 0;
    const std::string& data = host::fs.files[path_];
    if (pos_ >= data.size()) return 0;
    if (n > data.size() - pos_) n = data.size() - pos_;
    memcpy(buf, data.data() + pos_, n);
    pos_ += n;
    return n;
  }
  bool seek(size_t pos) { pos_ = pos; return true; }
  void close() { open_ = false; }

  static File at(const std::string& path, const char* mode) {
    File f;
    host::Fs& fs = host::fs;
    f.path_ = path;
    f.name_ = host::Fs::base(path);
    if (mode[0] == 'w') {
      if (fs.fail_open_for_write || fs.isDir(path) || !fs.isDir(host::Fs::parent(path)))
        return File();
      fs.files[path].clear();
      f.open_ = f.writable_ = true;
      return f;
    }
    if (fs.isDir(path)) {
      f.open_ = f.dir_ = true;
      for (const auto& d : fs.dirs)
        if (host::Fs::parent(d) == path) f.entries_.push_back(d);
      for (const auto& kv : fs.files)
        if (host::Fs::parent(kv.first) == path) f.entries_.push_back(kv.first);
      if (fs.reverse) f.entries_ = {f.entries_.rbegin(), f.entries_.rend()};
      return f;
    }
    if (!fs.files.count(path)) return File();
    f.open_ = true;
    return f;
  }

private:
  bool open_ = false, dir_ = false, writable_ = false;
  std::string path_, name_;
  size_t pos_ = 0;
  std::vector<std::string> entries_;
  size_t next_ = 0;
};

class LittleFSClass {
public:
  bool exists(const String& path) {
    return host::fs.isDir(path.c_str()) || host::fs.files.count(path.c_str());
  }
  bool mkdir(const String& path) {
    std::string p = path.c_str();
    if (host::fs.fail_mkdir || host::fs.isDir(p) || host::fs.files.count(p)) return false;
    if (!host::fs.isDir(host::Fs::parent(p))) return false;
    host::fs.dirs.insert(p);
    return true;
  }
  File open(const String& path, const char* mode = "r") { return File::at(path.c_str(), mode); }
  bool remove(const String& path) { return host::fs.files.erase(path.c_str()) == 1; }
  size_t usedBytes() { return host::fs.used; }
  size_t totalBytes() { return host::fs.total; }
};

inline LittleFSClass LittleFS;
