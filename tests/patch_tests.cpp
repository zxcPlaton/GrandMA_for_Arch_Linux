// Patch table and patched DMX output.
//
// These tests exist because the earlier output path assumed fixture N is channel
// N. That assumption is wrong for every patched show, so the mapping is now
// explicit and checked here rather than described in a comment.

#include "gma2port/patch.hpp"

#include <cassert>
#include <iostream>

using gma2port::PatchEntry;
using gma2port::PatchTable;
using gma2port::percent_to_dmx_patched;

void test_set_and_find() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 4}));
  const auto* e = p.find(1);
  assert(e != nullptr);
  assert(e->address == 10);
  assert(e->footprint == 4);
  assert(p.find(2) == nullptr);
  std::cout << "ok: patch stores an entry and reports missing fixtures\n";
}

// A fixture that would run past channel 512 must be refused: wrapping into the
// next universe would drive channels nobody aimed at.
void test_refuses_past_512() {
  PatchTable p;
  assert(!p.set(PatchEntry{1, 1, 510, 4}));
  assert(p.error().find("512") != std::string::npos);
  assert(p.size() == 0);
  // Exactly fitting is allowed.
  assert(p.set(PatchEntry{1, 1, 509, 4}));
  std::cout << "ok: patch refuses to run past channel 512\n";
}

void test_refuses_zero_footprint_and_address() {
  PatchTable p;
  assert(!p.set(PatchEntry{1, 1, 1, 0}));
  assert(!p.set(PatchEntry{1, 1, 0, 1}));
  assert(p.size() == 0);
  std::cout << "ok: patch rejects zero footprint and address 0\n";
}

// Patching the same fixture twice must replace, not duplicate, or the output
// would depend on insertion order.
void test_replaces_existing() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 2}));
  assert(p.set(PatchEntry{1, 1, 20, 2}));
  assert(p.size() == 1);
  assert(p.find(1)->address == 20);
  std::cout << "ok: re-patching a fixture replaces its entry\n";
}

// The real point: fixture 1 at address 10 must light channel 9, not channel 1.
void test_patched_output_address() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 1}));
  const auto frame = percent_to_dmx_patched({{1, 100.0}}, p, 1);
  assert(frame.size() == 512);
  assert(frame[9] == 255);
  assert(frame[0] == 0);
  std::cout << "ok: a patched fixture drives its patched channel, not channel 1\n";
}

// Unpatched fixtures must not appear anywhere: a guessed address could drive
// real hardware.
void test_unpatched_is_skipped() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 1}));
  const auto frame = percent_to_dmx_patched({{1, 100.0}, {2, 100.0}}, p, 1);
  int lit = 0;
  for (auto v : frame)
    if (v != 0)
      ++lit;
  assert(lit == 1);
  std::cout << "ok: unpatched fixtures are skipped, not guessed\n";
}

// A fixture patched into universe 2 must not be written into universe 1.
void test_universe_isolation() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 2, 10, 1}));
  const auto u1 = percent_to_dmx_patched({{1, 100.0}}, p, 1);
  const auto u2 = percent_to_dmx_patched({{1, 100.0}}, p, 2);
  // The first assertion is the one that matters: an earlier version compared the
  // same universe with itself, so it could not fail.
  assert(u1[9] == 0);
  assert(u2[9] == 255);
  assert(p.max_universe() == 2);
  std::cout << "ok: fixtures are written only into their own universe\n";
}

void test_percent_scaling_and_clamp() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 1, 1}));
  assert(percent_to_dmx_patched({{1, 50.0}}, p, 1)[0] == 128);
  assert(percent_to_dmx_patched({{1, 0.0}}, p, 1)[0] == 0);
  assert(percent_to_dmx_patched({{1, 100.0}}, p, 1)[0] == 255);
  assert(percent_to_dmx_patched({{1, 500.0}}, p, 1)[0] == 255);
  assert(percent_to_dmx_patched({{1, -20.0}}, p, 1)[0] == 0);
  std::cout << "ok: percentages scale and clamp\n";
}

int main() {
  test_set_and_find();
  test_refuses_past_512();
  test_refuses_zero_footprint_and_address();
  test_replaces_existing();
  test_patched_output_address();
  test_unpatched_is_skipped();
  test_universe_isolation();
  test_percent_scaling_and_clamp();
  std::cout << "all patch tests passed\n";
  return 0;
}
