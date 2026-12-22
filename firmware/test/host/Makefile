# Host-side detector tools. The detector is pure logic (no Arduino deps),
# so it compiles and runs on the laptop:
#   make test    — scenario suite; every real-world failure becomes a case here
#   make replay  — reads a serial capture (t_ms,weight_mg[,state]) on stdin,
#                  replays it through the detector, prints completed records.
#                  It can recover a shot the firmware missed.
#
# DisplayBus is pure logic too, and its test frames are real ones recorded
# off the machine (docs/reference/display-bus.md, "Captures"), not synthetic bit patterns.
CXX ?= clang++
# -UNDEBUG and the per-file #undef NDEBUG are belt and braces: this Makefile
# never defines NDEBUG, so every assertion is compiled in without them. What
# they defend against is a
# `make CXXFLAGS=-O2 -DNDEBUG`, which would otherwise silently compile away
# every check (several of these suites do work inside the assert, so the
# suites would not merely weaken, they would stop testing) and report a green
# run. The per-file #undef survives a command-line CXXFLAGS override; this
# flag does not.
CXXFLAGS = -std=c++17 -Wall -UNDEBUG

# `make test SAN=1` builds with AddressSanitizer and
# UndefinedBehaviorSanitizer, and either one aborts the test on its first
# report. `override`, so a CXXFLAGS given on the command line does not drop
# them.
ifeq ($(SAN),1)
override CXXFLAGS += -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
endif

# Every binary depends on this stamp, which is rewritten only when the
# compiler or its flags change. Without it `make test SAN=1` after a plain
# `make test` would rebuild nothing and report a green run with no
# sanitizer in it.
.flags: FORCE
	@echo '$(CXX) $(CXXFLAGS)' | cmp -s - $@ || echo '$(CXX) $(CXXFLAGS)' > $@
FORCE:

test: detector_test display_test machine_context_test machine_io_test armed_test brew_guard_test upload_policy_test spool_pick_test live_display_test pulse_log_test drive_bench_test press_test drivetest_test stop_at_weight_test pump_run_test spool_test detector_trace_test
	./detector_test
	./display_test
	./machine_context_test
	./machine_io_test
	./armed_test
	./brew_guard_test
	./upload_policy_test
	./spool_pick_test
	./live_display_test
	./pulse_log_test
	./drive_bench_test
	./press_test
	./drivetest_test
	./stop_at_weight_test
	./pump_run_test
	./spool_test
	./detector_trace_test

detector_test: detector_test.cpp ../../src/detector.cpp ../../src/detector.h .flags
	$(CXX) $(CXXFLAGS) -o $@ detector_test.cpp ../../src/detector.cpp

pulse_log_test: pulse_log_test.cpp ../../src/pulse_log.h .flags
	$(CXX) $(CXXFLAGS) -o $@ pulse_log_test.cpp

drive_bench_test: drive_bench_test.cpp ../../src/drive_bench.h .flags
	$(CXX) $(CXXFLAGS) -o $@ drive_bench_test.cpp

press_test: press_test.cpp ../../src/press.h ../../src/drive_bench.h .flags
	$(CXX) $(CXXFLAGS) -o $@ press_test.cpp

drivetest_test: drivetest_test.cpp ../../src/drivetest.h ../../src/press.h ../../src/drive_bench.h .flags
	$(CXX) $(CXXFLAGS) -o $@ drivetest_test.cpp

stop_at_weight_test: stop_at_weight_test.cpp ../../src/stop_at_weight.h shot_346.h shot_curves.h .flags
	$(CXX) $(CXXFLAGS) -o $@ stop_at_weight_test.cpp

live_display_test: live_display_test.cpp ../../src/live_display.h ../../src/display.h .flags
	$(CXX) $(CXXFLAGS) -o $@ live_display_test.cpp

display_test: display_test.cpp ../../src/display.cpp ../../src/display.h .flags
	$(CXX) $(CXXFLAGS) -o $@ display_test.cpp ../../src/display.cpp

pump_run_test: pump_run_test.cpp ../../src/pump_run.h ../../src/detector.cpp ../../src/detector.h ../../src/machine_context.h ../../src/machine_io.h ../../src/pulse_log.h ../../src/display.cpp ../../src/display.h .flags
	$(CXX) $(CXXFLAGS) -o $@ pump_run_test.cpp ../../src/detector.cpp ../../src/display.cpp

machine_context_test: machine_context_test.cpp ../../src/machine_context.h ../../src/machine_io.h ../../src/pulse_log.h ../../src/display.cpp ../../src/display.h .flags
	$(CXX) $(CXXFLAGS) -o $@ machine_context_test.cpp ../../src/display.cpp

machine_io_test: machine_io_test.cpp ../../src/machine_io.cpp ../../src/machine_io.h .flags
	$(CXX) $(CXXFLAGS) -o $@ machine_io_test.cpp ../../src/machine_io.cpp

armed_test: armed_test.cpp ../../src/detector.cpp ../../src/detector.h .flags
	$(CXX) $(CXXFLAGS) -o $@ armed_test.cpp ../../src/detector.cpp

# machine_io.h, not .cpp: BrewGuard uses only SwitchBank's enum constants, so
# the suite links without the object — but renumbering the Line enum MUST
# rebuild this, and only the header dependency makes that happen.
brew_guard_test: brew_guard_test.cpp ../../src/brew_guard.cpp ../../src/brew_guard.h ../../src/machine_io.h .flags
	$(CXX) $(CXXFLAGS) -o $@ brew_guard_test.cpp ../../src/brew_guard.cpp

upload_policy_test: upload_policy_test.cpp ../../src/upload_policy.cpp ../../src/upload_policy.h .flags
	$(CXX) $(CXXFLAGS) -o $@ upload_policy_test.cpp ../../src/upload_policy.cpp

spool_pick_test: spool_pick_test.cpp ../../src/spool_pick.cpp ../../src/spool_pick.h .flags
	$(CXX) $(CXXFLAGS) -o $@ spool_pick_test.cpp ../../src/spool_pick.cpp

# The one suite whose source needs the Arduino core: -Ishim supplies a
# stand-in for it and an in-memory LittleFS.
spool_test: spool_test.cpp ../../src/spool.cpp ../../src/spool.h ../../src/spool_pick.cpp ../../src/spool_pick.h ../../src/detector.h ../../src/machine_context.h ../../src/machine_io.h ../../src/pulse_log.h ../../src/display.h $(wildcard shim/*.h) .flags
	$(CXX) $(CXXFLAGS) -Ishim -o $@ spool_test.cpp ../../src/spool.cpp ../../src/spool_pick.cpp

detector_trace_test: detector_trace_test.cpp ../../src/detector.cpp ../../src/detector.h .flags
	$(CXX) $(CXXFLAGS) -o $@ detector_trace_test.cpp ../../src/detector.cpp

replay: replay.cpp ../../src/detector.cpp ../../src/detector.h .flags
	$(CXX) $(CXXFLAGS) -o $@ replay.cpp ../../src/detector.cpp

clean:
	rm -f detector_test display_test machine_context_test pump_run_test machine_io_test armed_test \
	      brew_guard_test upload_policy_test spool_pick_test live_display_test pulse_log_test drive_bench_test press_test drivetest_test stop_at_weight_test spool_test detector_trace_test replay
	rm -rf *.dSYM .flags
.PHONY: test clean FORCE
