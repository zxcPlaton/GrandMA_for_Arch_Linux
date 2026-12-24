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

// Two fixtures must not share a channel. Allowing the overlap makes the result
// depend on iteration order, and a real console refuses it.
void test_overlap_is_refused() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 4})); // occupies 10..13

  // Fixture 2 starting inside fixture 1's footprint must be refused.
  assert(!p.set(PatchEntry{2, 1, 12, 1}));
  assert(p.error().find("overlap") != std::string::npos);
  // Straddling from below as well.
  assert(!p.set(PatchEntry{3, 1, 8, 4})); // 8..11 overlaps 10..13
  // 14 is free: exactly one past the end.
  assert(p.set(PatchEntry{4, 1, 14, 1}));
  // The same channels in a different universe are independent.
  assert(p.set(PatchEntry{5, 2, 10, 4}));
  // Re-patching a fixture onto its own range is not a self-overlap.
  assert(p.set(PatchEntry{1, 1, 10, 4}));
  std::cout << "ok: overlapping patches are refused, adjacent and other-universe are fine\n";
}

// A multi-channel fixture must reserve its whole footprint, so the next fixture
// cannot be patched into the middle of it.
void test_footprint_is_reserved() {
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 6})); // 10..15
  assert(!p.set(PatchEntry{2, 1, 15, 1})); // last channel of fixture 1
  assert(p.set(PatchEntry{2, 1, 16, 1}));
  // Explicit intensity at offset zero drives only that slot; the rest stay
  // dark rather than inventing other parameters.
  p.set_channel_attribute(1, 0, "DIM");
  const auto frame = percent_to_dmx_patched({{1, 100.0}}, p, 1);
  assert(frame[9] == 255);
  assert(frame[10] == 0);
  assert(frame[15] == 0);
  std::cout << "ok: a fixture reserves its whole footprint\n";
}

// The whole point of fixture types: four attributes of one fixture must reach
// four different wire channels. Before this, every colour command wrote channel 1
// and channels 2..4 stayed dark, so red, green and blue all looked identical.
void test_rgbw_attributes_land_on_their_own_channels() {
  gma2port::PatchTable patch;
  PatchEntry e;
  e.fixture = 1;
  e.universe = 1;
  e.address = 11;
  e.footprint = 4;
  assert(patch.set(e));
  patch.set_type(1, "RGBW");

  std::map<int, double> values{{1, 100.0}};
  gma2port::AttributeLevels attrs{
      {{1, "red"}, 100.0}, {{1, "green"}, 50.0}, {{1, "blue"}, 25.0}, {{1, "white"}, 0.0}};
  const auto frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  // RGBW has no dim attribute, so the fixture level is a master over the colour
  // channels: red 100% stays 255, green 50% -> 128, blue 25% -> 64, white 0 -> 0.
  assert(frame[10] == 255); // red
  assert(frame[11] == 128); // green 50%
  assert(frame[12] == 64);  // blue 25%
  assert(frame[13] == 0);   // white 0%

  // And the level really is a master: at 50% every colour halves, so channels do
  // not stay pinned at their staged values.
  const auto half = gma2port::percent_to_dmx_patched({{1, 50.0}}, patch, 1, attrs);
  assert(half[10] == 128);
  assert(half[11] == 64);
  assert(half[12] == 32);
  std::cout << "ok: RGBW attributes reach four distinct channels\n";
}

// An untyped fixture has no attribute map, so an attribute level must not land on
// some guessed channel.
void test_attribute_on_untyped_fixture_is_ignored() {
  gma2port::PatchTable patch;
  PatchEntry e;
  e.fixture = 1;
  e.universe = 1;
  e.address = 1;
  assert(patch.set(e));
  gma2port::AttributeLevels attrs{{ {1, "red"}, 100.0}};
  const auto frame = gma2port::percent_to_dmx_patched({}, patch, 1, attrs);
  for (int i = 0; i < 8; ++i)
    assert(frame[static_cast<std::size_t>(i)] == 0);
  std::cout << "ok: an attribute on an untyped fixture writes nothing\n";
}

// A named type the port does not implement must be refused, not silently stored.
void test_unknown_type_is_refused() {
  assert(gma2port::find_profile("RGBW") != nullptr);
  assert(gma2port::find_profile("rgbw") != nullptr);
  assert(gma2port::find_profile("NOPE") == nullptr);
  assert(gma2port::find_profile("RGBW")->footprint() == 4);
  assert(gma2port::find_profile("WASH")->offset_of("dim") == 0);
  assert(gma2port::find_profile("RGB")->offset_of("blue") == 2);
  // "colour" is an alias for the red control, as a user would expect.
  assert(gma2port::find_profile("RGB")->offset_of("colour") == 0);
  std::cout << "ok: unknown fixture types are refused\n";
}

// A 16-bit pan must use two channels. With one channel the value quantises to
// 256 steps, so a slow sweep jumps visibly; the fine channel exists precisely to
// get finer than that.
void test_sixteen_bit_pan_writes_coarse_and_fine() {
  const auto* spot = gma2port::find_profile("SPOT");
  assert(spot != nullptr);
  // dim + pan(coarse,fine) + tilt(coarse,fine) + rgb = 8 channels.
  assert(spot->footprint() == 8);
  assert(spot->offset_of("pan") == 1);
  assert(spot->fine_offset_of("pan") == 2);
  assert(spot->offset_of("tilt") == 3);
  assert(spot->fine_offset_of("tilt") == 4);
  // An 8-bit attribute has no fine channel.
  assert(spot->fine_offset_of("red") == -1);

  gma2port::PatchTable patch;
  assert(patch.set(PatchEntry{1, 1, 1, 8}));
  patch.set_type(1, "SPOT");

  gma2port::AttributeLevels attrs{{{1, "pan"}, 50.0}};
  const auto frame = gma2port::percent_to_dmx_patched({{1, 100.0}}, patch, 1, attrs);
  // 50% of 65535 is 32767.5, which rounds to 32768 = 0x8000 -> coarse 0x80, fine
  // 0x00. My first version of this test expected 0x7FFF, which is the truncating
  // answer; the code rounds, and rounding is the correct behaviour for a level.
  assert(frame[1] == 0x80);
  assert(frame[2] == 0x00);

  // 25% = 16383.75 -> 16384 = 0x4000.
  const auto quarter = gma2port::percent_to_dmx_patched(
      {{1, 100.0}}, patch, 1, gma2port::AttributeLevels{{{1, "pan"}, 25.0}});
  assert(quarter[1] == 0x40);
  assert(quarter[2] == 0x00);

  auto pair_of = [&](double pct) {
    const auto f = gma2port::percent_to_dmx_patched(
        {{1, 100.0}}, patch, 1, gma2port::AttributeLevels{{{1, "pan"}, pct}});
    return std::pair<int, int>(f[1], f[2]);
  };
  // Two values separated by 0.01% must differ: at 8-bit they would be identical.
  assert(pair_of(50.0) != pair_of(50.01));
  const auto lo = pair_of(0.0);
  const auto hi = pair_of(100.0);
  assert(lo.first == 0 && lo.second == 0);
  assert(hi.first == 255 && hi.second == 255);
  std::cout << "ok: 16-bit pan writes coarse and fine channels\n";
}

// Mirroring a pan or tilt axis is a patch property of how a mover is hung. The wire
// value must be the mirror, while the value the console holds stays what the operator
// typed -- otherwise un-inverting would double the error instead of fixing it.
// The same mirroring, but for a fixture that comes from a show file.
//
// The test above uses a typed fixture (SPOT) and therefore passed while inversion was
// broken for every real show: a show-loaded fixture carries no type name, so its pan and
// tilt come from the file's own channel -> attribute map and return down a different
// branch. That branch had no mirror at all, so `Invert Pan` answered ok, stored the flag,
// and put the un-inverted level on the wire. A real show's fixtures are ALL this case,
// which is why testing only the profile path proved nothing about the product.
void test_inverted_pan_mirrors_show_channel_fixtures() {
  gma2port::PatchTable patch;
  patch.set(gma2port::PatchEntry{1, 1, 1, 8});
  // No set_type(): exactly what loading a show produces.
  assert(patch.type_of(1).empty());
  // The show's own map: pan on the fixture's first channel, tilt on its second.
  patch.set_channel_attribute(1, 1, "pan");
  patch.set_channel_attribute(1, 2, "tilt");

  gma2port::AttributeLevels attrs;
  attrs[{1, "pan"}] = 25.0;
  attrs[{1, "tilt"}] = 25.0;
  const std::map<int, double> values;

  auto frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  const std::size_t pan_addr = 1; // fixture address 1, channel offset 1
  const std::size_t tilt_addr = 2;
  assert(frame[pan_addr] == 64);
  assert(frame[tilt_addr] == 64);

  patch.set_inverted(1, true, false);
  frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  assert(frame[pan_addr] == 191);  // 100 - 25 = 75% -> 191
  assert(frame[tilt_addr] == 64);  // tilt untouched

  patch.set_inverted(1, false, true);
  frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  assert(frame[pan_addr] == 64);
  assert(frame[tilt_addr] == 191);

  // Print, like every other test in this file. Without it a passing run and a test that
  // was never called produce identical output, which is how a removed call goes unnoticed.
  std::cout << "ok: inverted pan mirrors show-loaded fixtures too\n";
}

void test_inverted_pan_mirrors_the_wire_only() {
  gma2port::PatchTable patch;
  gma2port::PatchEntry e;
  e.fixture = 1;
  e.universe = 1;
  e.address = 1;
  e.footprint = 8;
  assert(patch.set(e));
  patch.set_type(1, "SPOT");

  gma2port::AttributeLevels attrs;
  attrs[{1, "pan"}] = 25.0;
  attrs[{1, "tilt"}] = 25.0;
  const std::map<int, double> values;

  // Nothing inverted: pan and tilt both carry a quarter of their range.
  auto frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  const std::size_t pan_coarse = 1; // SPOT: pan at offset 1, tilt at offset 3
  const std::size_t tilt_coarse = 3;
  const auto plain_pan = frame[pan_coarse];
  const auto plain_tilt = frame[tilt_coarse];
  assert(plain_pan == 64); // 25% of 255
  assert(plain_tilt == 64);

  // Invert pan only: pan mirrors, tilt does not move.
  patch.set_inverted(1, true, false);
  assert(patch.pan_inverted(1));
  assert(!patch.tilt_inverted(1));
  frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  assert(frame[pan_coarse] == static_cast<std::uint8_t>(255 - plain_pan));
  assert(frame[tilt_coarse] == plain_tilt);

  // Invert both: both mirror independently.
  patch.set_inverted(1, true, true);
  frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  assert(frame[pan_coarse] == static_cast<std::uint8_t>(255 - plain_pan));
  assert(frame[tilt_coarse] == static_cast<std::uint8_t>(255 - plain_tilt));

  // The staged level is untouched by mirroring: the console still holds 25%.
  assert(attrs.at({1, "pan"}) == 25.0);

  // Clearing both axes leaves no stale entry that a later reader could trust.
  patch.set_inverted(1, false, false);
  assert(!patch.pan_inverted(1));
  assert(!patch.tilt_inverted(1));
  frame = gma2port::percent_to_dmx_patched(values, patch, 1, attrs);
  assert(frame[pan_coarse] == plain_pan);

  // An unpatched fixture is never inverted, so the common path needs no entry.
  assert(!patch.pan_inverted(99));
  assert(!patch.tilt_inverted(99));
}

void test_dimmer_mapping_is_evidence_based() {
  using namespace gma2port;
  PatchTable p;
  assert(p.set(PatchEntry{1, 1, 10, 4}));
  p.set_type(1, "Custom");
  p.set_channel_attribute(1, 0, "PAN");
  p.set_channel_attribute(1, 2, "DIM");
  auto frame = percent_to_dmx_patched({{1, 50.0}}, p, 1);
  assert(frame[9] == 0 && frame[11] == 128);
  assert(resolve_dimmer(p, 1).offset == 2);
  // Duplicate dimmer labels are ambiguous, not permission to choose either.
  p.set_channel_attribute(1, 3, "DIMMER");
  frame = percent_to_dmx_patched({{1, 50.0}}, p, 1);
  assert(frame[9] == 0 && frame[11] == 0 && frame[12] == 0);
  p.clear_channel_attributes(1);
  p.set_channel_attribute(1, 4, "DIM"); // beyond footprint, must not write neighbour
  frame = percent_to_dmx_patched({{1, 50.0}}, p, 1);
  assert(frame[9] == 0 && frame[13] == 0);
  p.clear_channel_attributes(1);
  assert(resolve_dimmer(p, 1).kind == DimmerKind::Unavailable);
  p.set_type(1, "DIMMER");
  p.set_channel_attribute(1, 0, "PAN");
  assert(resolve_dimmer(p, 1).kind == DimmerKind::Unavailable);
  p.clear_channel_attributes(1);
  p.set_type(1, "RGBW");
  p.set_channel_attribute(1, 0, "RED");
  frame = percent_to_dmx_patched({{1, 50.0}}, p, 1, {{{1,"red"}, 100.0}});
  assert(frame[9] == 128);
  p.set_channel_attribute(1, 2, "DIM");
  frame = percent_to_dmx_patched({{1, 50.0}}, p, 1, {{{1,"red"}, 100.0}});
  assert(frame[9] == 255 && frame[11] == 128); // explicit physical intensity beats virtual
  std::cout << "ok: explicit DIM wins, invalid/ambiguous layouts do not guess, virtual RGBW remains\n";
}

int main() {
  test_dimmer_mapping_is_evidence_based();
  test_set_and_find();
  test_refuses_past_512();
  test_refuses_zero_footprint_and_address();
  test_replaces_existing();
  test_patched_output_address();
  test_unpatched_is_skipped();
  test_universe_isolation();
  test_percent_scaling_and_clamp();
  test_overlap_is_refused();
  test_footprint_is_reserved();
  test_rgbw_attributes_land_on_their_own_channels();
  test_attribute_on_untyped_fixture_is_ignored();
  test_unknown_type_is_refused();
  test_sixteen_bit_pan_writes_coarse_and_fine();
  test_inverted_pan_mirrors_show_channel_fixtures();
  test_inverted_pan_mirrors_the_wire_only();
  std::cout << "all patch tests passed\n";
  return 0;
}
