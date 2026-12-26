#include "gma2port/show_save.hpp"
#include "gma2port/programmer.hpp"

#include <cassert>
#include <cstdio>
#include <fstream>
#include <unistd.h>
#include <iostream>
#include <string>

namespace {

void test_round_trip_preserves_everything() {
  gma2port::SavedShow in;
  gma2port::SavedCue c;
  c.sequence = 2;
  c.number = 7;
  c.timing.fade = 2.5;
  c.timing.delay = 1.0;
  c.values = {{1, 100.0}, {3, 50.0}};
  in.cues.push_back(c);

  gma2port::SavedEffect e;
  e.number = 1;
  e.name = "chase";
  e.fixtures = {1, 3};
  e.base = 50.0;
  e.width = 80.0;
  e.period = 2.0;
  e.phase = 0.25;
  in.effects.push_back(e);

  gma2port::SavedExecutor x;
  x.number = 1;
  x.label = "MAIN";
  x.fader = 0.4;
  x.button_on = true;
  in.executors.push_back(x);

  const std::string path = "/tmp/gma2port_roundtrip.show";
  std::string err;
  assert(gma2port::save_show(path, in, err));

  gma2port::SavedShow out;
  assert(gma2port::load_show(path, out, err));
  std::remove(path.c_str());

  assert(out.cues.size() == 1);
  assert(out.cues[0].sequence == 2 && out.cues[0].number == 7);
  assert(out.cues[0].timing.fade && *out.cues[0].timing.fade == 2.5);
  assert(out.cues[0].timing.delay && *out.cues[0].timing.delay == 1.0);
  assert(out.cues[0].values.at(1) == 100.0);
  assert(out.cues[0].values.at(3) == 50.0);

  assert(out.effects.size() == 1);
  assert(out.effects[0].name == "chase");
  assert(out.effects[0].fixtures.size() == 2);
  assert(out.effects[0].base == 50.0);
  assert(out.effects[0].phase == 0.25);

  assert(out.executors.size() == 1);
  assert(out.executors[0].fader == 0.4);
  assert(out.executors[0].button_on);
  std::cout << "ok: every field survives a save/load round trip\n";
}

void test_executor_address_compatibility() {
  using namespace gma2port;
  char path[]="/tmp/gma2-executor-map-XXXXXX";
  const auto fd=::mkstemp(path); assert(fd>=0); ::close(fd);
  std::string err;
  SavedShow loaded;
  // No metadata: legacy .show still addresses its first assignment as 201.
  { std::ofstream out(path); out<<"gma2port-show 1\nexecutor 1 \"Old left\" seq=8 fader=0.5 on=0\n"; }
  assert(load_show(path,loaded,err));
  auto bank=make_saved_bank(loaded);
  assert(bank.addressing()==ExecutorAddressing::Legacy && bank.command_slot(201)==0 && bank.sequence_of(0)==8);
  bank.new_show();
  Console desk;
  const auto blank=snapshot(desk,bank);
  assert(blank.executors.empty() && blank.executor_addressing==ExecutorAddressing::Physical);
  assert(save_show(path,blank,err) && load_show(path,loaded,err));
  bank=make_saved_bank(loaded);
  assert(bank.size()==220 && bank.sequence_of(200)==0 && bank.command_slot(201)==200);
  assert(bank.make_physical_page_available(1) && bank.assign_sequence(420,7));
  bank.set_fader(100,0.27);   // even an empty fader may have an authored value
  const auto data=snapshot(desk,bank);
  assert(data.executors.size()==2 && save_show(path,data,err) && load_show(path,loaded,err));
  bank=make_saved_bank(loaded);
  assert(bank.display_slot(1,201)==420 && bank.sequence_of(420)==7 && bank.fader(100)==0.27);
  std::vector<Executor> imported(30);
  for(unsigned i=0;i<30;++i) imported[i].number=static_cast<int>(i+1);
  imported[0].sequence=3; imported[0].label="Native button";
  bank.restore_slots(std::move(imported),ExecutorAddressing::NativeButtons);
  assert(save_show(path,snapshot(desk,bank),err) && load_show(path,loaded,err));
  bank=make_saved_bank(loaded);
  assert(bank.addressing()==ExecutorAddressing::NativeButtons && !bank.display_slot(0,1));
  assert(bank.display_slot(0,201)==0 && bank.sequence_of(0)==3);
  const auto kept=loaded;
  for(const char* body : {"executor-addressing unknown\n",
       "executor-addressing physical-v1\nexecutor-addressing native-buttons-v1\n"}) {
    { std::ofstream out(path); out<<"gma2port-show 2\n"<<body; }
    assert(!load_show(path,loaded,err) && same_show_data(kept,loaded));
  }
  ::unlink(path);
  std::cout<<"ok: old flat mapping, exact native buttons and sparse physical Save/Load; bad metadata atomic\n";
}

// An unset timing must stay unset, not become 0.0; the two mean different things
// on the console (snap vs zero-length fade).
void test_unset_timing_stays_unset() {
  gma2port::SavedShow in;
  gma2port::SavedCue c;
  c.sequence = 1;
  c.number = 1;
  c.values = {{1, 10.0}};
  in.cues.push_back(c);

  const std::string path = "/tmp/gma2port_unset.show";
  std::string err;
  assert(gma2port::save_show(path, in, err));
  gma2port::SavedShow out;
  assert(gma2port::load_show(path, out, err));
  std::remove(path.c_str());

  assert(!out.cues[0].timing.fade);
  assert(!out.cues[0].timing.delay);
  std::cout << "ok: unset timing stays unset across a round trip\n";
}

// A foreign file must be rejected, not loaded as an empty show: silently losing
// data would be worse than a clear error.
void test_foreign_file_rejected() {
  const std::string path = "/tmp/gma2port_foreign.show";
  FILE* f = std::fopen(path.c_str(), "w");
  assert(f != nullptr);
  std::fputs("gma2-3.9.binary\nsome bytes\n", f);
  std::fclose(f);

  gma2port::SavedShow out;
  std::string err;
  assert(!gma2port::load_show(path, out, err));
  assert(err.find("not a gma2port show") != std::string::npos);
  std::remove(path.c_str());
  std::cout << "ok: a foreign file is rejected with a clear error\n";
}

// A truncated record must fail rather than produce a half-loaded show.
void test_malformed_rejected() {
  const std::string path = "/tmp/gma2port_bad.show";
  FILE* f = std::fopen(path.c_str(), "w");
  assert(f != nullptr);
  std::fputs("gma2port-show 1\ncue 1 1 fade=2.5\n", f); // missing delay=
  std::fclose(f);

  gma2port::SavedShow out;
  std::string err;
  assert(!gma2port::load_show(path, out, err));
  assert(!err.empty());
  std::remove(path.c_str());
  std::cout << "ok: a malformed record is rejected\n";
}

// A value outside 0..100 must be refused at load, not silently clamped.
void test_out_of_range_value_rejected() {
  const std::string path = "/tmp/gma2port_range.show";
  FILE* f = std::fopen(path.c_str(), "w");
  assert(f != nullptr);
  std::fputs("gma2port-show 1\ncue 1 1 fade=- delay=-\nv 1 150\n", f);
  std::fclose(f);

  gma2port::SavedShow out;
  std::string err;
  assert(!gma2port::load_show(path, out, err));
  std::remove(path.c_str());
  std::cout << "ok: an out-of-range value is rejected at load\n";
}

// The console bridge must actually restore cues, not just report success.
void test_console_snapshot_round_trip() {
  gma2port::Console console;
  gma2port::SavedShow saved;
  gma2port::SavedCue sc;
  sc.sequence = 1;
  sc.number = 3;
  sc.timing.fade = 1.5;
  sc.values = {{2, 75.0}};
  saved.cues.push_back(sc);

  gma2port::ExecutorBank bank;
  gma2port::restore(saved, console, bank);

  assert(console.cues().size() == 1);
  assert(console.cues()[0].number == 3);
  assert(console.cues()[0].timing.fade && *console.cues()[0].timing.fade == 1.5);
  assert(console.cues()[0].values.at(2) == 75.0);

  const auto snap = gma2port::snapshot(console, bank);
  assert(snap.cues.size() == 1);
  assert(snap.cues[0].values.at(2) == 75.0);
  std::cout << "ok: the console bridge restores and re-snapshots a cue\n";
}

// The patch is part of the show. Before this test existed every save silently
// dropped it, and a reloaded show lit fixture N on channel N instead.
void test_patch_survives_save_and_load() {
  const std::string path = "/tmp/gma2port_patch.show";
  gma2port::SavedShow s;
  s.patches.push_back(gma2port::PatchEntry{1, 2, 10, 4, "WALL COLOR 2 R"});
  s.patches.push_back(gma2port::PatchEntry{7, 1, 500, 2, "WALL WHITE 1 L"});
  std::string err;
  assert(gma2port::save_show(path, s, err));

  gma2port::SavedShow back;
  assert(gma2port::load_show(path, back, err));
  std::remove(path.c_str());
  assert(back.patches.size() == 2);
  assert(back.patches[0].fixture == 1);
  assert(back.patches[0].universe == 2);
  assert(back.patches[0].address == 10);
  assert(back.patches[0].footprint == 4);
  assert(back.patches[1].address == 500);
  std::cout << "ok: the patch survives a save/load round trip\n";
}

// Loading replaces the patch rather than merging it: a stale entry would seize
// channels the loaded show never mentioned.
void test_load_replaces_console_patch() {
  gma2port::Console console;
  gma2port::ExecutorBank bank;
  assert(console.patch().set(gma2port::PatchEntry{9, 1, 100, 1}));

  gma2port::SavedShow s;
  s.patches.push_back(gma2port::PatchEntry{1, 3, 20, 1});
  gma2port::restore(s, console, bank);

  assert(console.patch().size() == 1);
  assert(console.patch().find(9) == nullptr);
  const auto* e = console.patch().find(1);
  assert(e != nullptr && e->universe == 3 && e->address == 20);

  const auto snap = gma2port::snapshot(console, bank);
  assert(snap.patches.size() == 1);
  assert(snap.patches[0].address == 20);
  std::cout << "ok: loading replaces the patch and the snapshot keeps it\n";
}

// A patch line without universe or address must be refused, not defaulted: the
// default would be a real channel somebody did not choose.
void test_patch_line_needs_universe_and_address() {
  const std::string path = "/tmp/gma2port_badpatch.show";
  FILE* f = std::fopen(path.c_str(), "w");
  assert(f != nullptr);
  std::fputs("gma2port-show 1\npatch 1 address=10\n", f);
  std::fclose(f);

  gma2port::SavedShow out;
  std::string err;
  assert(!gma2port::load_show(path, out, err));
  std::remove(path.c_str());
  assert(err.find("universe") != std::string::npos);
  std::cout << "ok: a patch line missing its universe is rejected\n";
}

} // namespace

// A saved RGBW must come back as an RGBW. Without the type it would reload as four
// anonymous channels and every colour attribute would go dark on the next load.
void test_fixture_type_survives_save_and_load() {
  const std::string path = "/tmp/gma2port_type.show";
  gma2port::SavedShow s;
  s.patches.push_back(gma2port::PatchEntry{1, 1, 11, 4});
  s.patch_types[1] = "RGBW";
  s.patches.push_back(gma2port::PatchEntry{2, 1, 20, 1});
  std::string err;
  assert(gma2port::save_show(path, s, err));

  gma2port::SavedShow back;
  assert(gma2port::load_show(path, back, err));
  std::remove(path.c_str());
  assert(back.patch_types.size() == 1);
  assert(back.patch_types.at(1) == "RGBW");
  // A fixture with no type must not gain a bogus one on the round trip.
  assert(back.patch_types.count(2) == 0);

  // Restoring into a console must reproduce the attribute layout, which is the
  // behaviour a user actually notices: colour still works after a reload.
  gma2port::Console console(nullptr);
  gma2port::ExecutorBank bank;
  gma2port::restore(back, console, bank);
  assert(console.patch().type_of(1) == "RGBW");
  assert(console.patch().type_of(2).empty());
  std::cout << "ok: fixture types survive a save/load round trip\n";
}

// Colour stored in a cue has to survive Save/Load. Before this the cue record kept
// only dimmer values, so a saved show reloaded with intensity and no colour at
// all -- the fixtures would come back white.
void test_cue_attributes_survive_save_and_load() {
  const std::string path = "/tmp/gma2port_cueattr.show";
  gma2port::SavedShow s;
  gma2port::SavedCue c;
  c.sequence = 1;
  c.number = 3;
  c.timing.fade = 2.5;
  c.values[1] = 100.0;
  c.attributes[{1, "red"}] = 100.0;
  c.attributes[{1, "blue"}] = 25.0;
  s.cues.push_back(c);
  std::string err;
  assert(gma2port::save_show(path, s, err));

  gma2port::SavedShow back;
  assert(gma2port::load_show(path, back, err));
  std::remove(path.c_str());
  assert(back.cues.size() == 1);
  const auto& bc = back.cues.front();
  assert(bc.number == 3);
  assert(bc.timing.fade.has_value() && *bc.timing.fade == 2.5);
  assert(bc.attributes.size() == 2);
  assert(bc.attributes.at({1, "red"}) == 100.0);
  assert(bc.attributes.at({1, "blue"}) == 25.0);
  // Dimensions must not be confused: the dimmer is 100, not the blue level.
  assert(bc.values.at(1) == 100.0);
  std::cout << "ok: cue attributes survive a save/load round trip\n";
}

// A cue's name has to survive Save/Load. It did not: SavedCue had no label field at
// all, so the writer had nothing to write and the reader nothing to fill. Measured
// on a real two-cue show before the fix -- in memory label='second look', after a
// reload the label was gone entirely. Names with spaces are the interesting case,
// because the `cue` line is whitespace-tokenised; that is why the label travels as
// its own `clabel` record, the same shape `glabel` already uses for groups.
void test_cue_labels_survive_save_and_load() {
  const std::string path = "/tmp/gma2port_cuelabel.show";
  gma2port::SavedShow s;
  gma2port::SavedCue a;
  a.sequence = 1;
  a.number = 1;
  a.label = "first look";
  a.values[1] = 50.0;
  gma2port::SavedCue b;
  b.sequence = 1;
  b.number = 2;
  b.label = "second look, with a comma";
  b.values[1] = 75.0;
  b.block = true;
  gma2port::SavedCue plain; // no label at all must stay empty, not become "-"
  plain.sequence = 1;
  plain.number = 3;
  plain.values[1] = 10.0;
  s.cues = {a, b, plain};

  std::string err;
  assert(gma2port::save_show(path, s, err));
  gma2port::SavedShow back;
  assert(gma2port::load_show(path, back, err));
  std::remove(path.c_str());

  assert(back.cues.size() == 3);
  assert(back.cues.at(0).label == "first look");
  assert(back.cues.at(1).label == "second look, with a comma");
  assert(back.cues.at(2).label.empty());
  // The surrounding record must still be intact: a label is not allowed to eat
  // the values or the block flag that follow it.
  assert(back.cues.at(1).values.at(1) == 75.0);
  assert(back.cues.at(1).block);
  assert(back.cues.at(0).values.at(1) == 50.0);
  assert(!back.cues.at(0).block);
  std::cout << "ok: cue labels survive a save/load round trip\n";
}

// A clabel that names a cue the file does not contain is a corrupt or hand-edited
// file. Loading it silently would put a name on nothing; refusing keeps the file
// honest, the same way an orphan `v` line is refused.
void test_cue_label_for_missing_cue_is_refused() {
  const std::string path = "/tmp/gma2port_badclabel.show";
  {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    assert(f != nullptr);
    std::fputs("gma2port-show 1\n", f);
    std::fputs("cue 1 1 fade=- delay=-\n", f);
    std::fputs("clabel 1 9 orphan name\n", f);
    std::fclose(f);
  }
  gma2port::SavedShow back;
  std::string err;
  const bool loaded = gma2port::load_show(path, back, err);
  std::remove(path.c_str());
  assert(!loaded);
  assert(err.find("cue label for missing cue") != std::string::npos);
  std::cout << "ok: a cue label naming a missing cue is refused\n";
}

// A typed preset (goal.txt:530 `Store Preset 1.2`) must be written as the address a user types, not as
// the internal map key. The key still has to come back correctly -- an opaque number round-trips fine
// and would hide the defect from any test that only checked the loaded values, so this checks the FILE
// TEXT and the loaded key together.
void test_typed_preset_address_is_written_as_an_address() {
  gma2port::SavedShow in;
  gma2port::SavedPreset p;
  p.values = {{1, 100.0}};
  in.presets[gma2port::Programmer::preset_key(1, 2)] = p;
  gma2port::SavedPreset flat;
  flat.values = {{2, 40.0}};
  in.presets[7] = flat; // a flat preset keeps its plain integer

  const std::string path = "/tmp/gma2port_typedpreset.show";
  std::string err;
  assert(gma2port::save_show(path, in, err));

  // The file must show the address and must NOT show the internal key.
  std::string text;
  {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    assert(f != nullptr);
    char buf[4096];
    const std::size_t n = std::fread(buf, 1, sizeof buf, f);
    std::fclose(f);
    text.assign(buf, n);
  }
  assert(text.find("preset 1.2") != std::string::npos);
  assert(text.find("preset 7") != std::string::npos);
  assert(text.find("101002") == std::string::npos);

  gma2port::SavedShow out;
  assert(gma2port::load_show(path, out, err));
  std::remove(path.c_str());
  assert(out.presets.size() == 2);
  // The address survives as the same key the model uses.
  assert(out.presets.count(gma2port::Programmer::preset_key(1, 2)) == 1);
  assert(out.presets.count(7) == 1);
  assert(out.presets.at(gma2port::Programmer::preset_key(1, 2)).values.at(1) == 100.0);
  // And it must not have been mistaken for the flat preset 7.
  assert(out.presets.at(7).values.at(2) == 40.0);
  std::cout << "ok: a typed preset is saved as its address and reloads to the same key\n";
}

// Audit R3 P0-D: `std::stoul("bad")` threw out_of_range out of load_show and aborted the process
// (exit 134) instead of returning a load error. Every numeric record field must fail by NAME.
void test_non_numeric_record_fields_are_refused_not_thrown() {
  const char* bodies[] = {
      "patch 42 universe=1 address=bad\n",
      "patch 42 universe=1 address=13 footprint=notanumber\n",
  };
  for (const char* body : bodies) {
    const std::string path = "/tmp/gma2port_badnum.show";
    {
      std::FILE* f = std::fopen(path.c_str(), "wb");
      assert(f != nullptr);
      std::fputs("gma2port-show 1\n", f);
      std::fputs(body, f);
      std::fclose(f);
    }
    gma2port::SavedShow out;
    std::string err;
    const bool loaded = gma2port::load_show(path, out, err);
    std::remove(path.c_str());
    assert(!loaded);
    assert(err.find("bad patch") != std::string::npos);
  }
  std::cout << "ok: non-numeric patch fields are a named load error, not an exception\n";
}

// Audit R3 P0-A: the label file form is now the operator's address ("1.2"), and the old packed
// integer is accepted only if it decodes to a valid typed address. A colliding/out-of-range value
// is refused rather than aliasing another preset.
void test_preset_label_address_form_and_bounds() {
  const std::string path = "/tmp/gma2port_plabel.show";
  {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    assert(f != nullptr);
    std::fputs("gma2port-show 1\n", f);
    std::fputs("plabel 1.2 RED\n", f);
    std::fputs("plabel 7 flat\n", f);
    std::fputs("plabel 105001 legacy\n", f); // packed form written by older files = typed 5.1
    std::fclose(f);
  }
  gma2port::SavedShow out;
  std::string err;
  assert(gma2port::load_show(path, out, err));
  std::remove(path.c_str());
  assert(out.preset_labels.at(gma2port::Programmer::preset_key(1, 2)) == "RED");
  assert(out.preset_labels.at(7) == "flat");
  assert(out.preset_labels.at(gma2port::Programmer::preset_key(5, 1)) == "legacy");

  // Out-of-range slot and an address beyond the representable type range are refused, never
  // wrapped onto another preset.
  const char* bads[] = {"plabel 5.1001 wrapped\n", "plabel 2100000000 far\n"};
  for (const char* bad : bads) {
    {
      std::FILE* f = std::fopen(path.c_str(), "wb");
      assert(f != nullptr);
      std::fputs("gma2port-show 1\n", f);
      std::fputs(bad, f);
      std::fclose(f);
    }
    gma2port::SavedShow badout;
    std::string baderr;
    const bool loaded = gma2port::load_show(path, badout, baderr);
    std::remove(path.c_str());
    assert(!loaded);
    assert(baderr.find("bad preset label") != std::string::npos);
  }
  std::cout << "ok: preset labels use the address form and out-of-range addresses are refused\n";
}

// Audit R3 §3.3: channel -> attribute links were dropped by the port format, so a saved rig came back
// with no attribute columns and no way to name a colour/position channel.
void test_channel_attributes_survive_save_and_load() {
  gma2port::SavedShow in;
  gma2port::PatchEntry p;
  p.fixture = 2;
  p.universe = 1;
  p.address = 10;
  p.footprint = 6;
  in.patches.push_back(p);
  in.channel_attributes[{2, 0}] = "DIM";
  in.channel_attributes[{2, 3}] = "COLOR1";
  in.channel_attributes[{2, 4}] = "GOBO 1";

  const std::string path = "/tmp/gma2port_cattr.show";
  std::string err;
  assert(gma2port::save_show(path, in, err));

  gma2port::SavedShow out;
  assert(gma2port::load_show(path, out, err));
  std::remove(path.c_str());
  assert(out.channel_attributes.size() == 3);
  assert(out.channel_attributes.at({2, 0}) == "DIM");
  assert(out.channel_attributes.at({2, 3}) == "COLOR1");
  assert(out.channel_attributes.at({2, 4}) == "GOBO 1");
  std::cout << "ok: channel attribute links survive a port-format save\n";
}

int main() {
  test_round_trip_preserves_everything();
  test_executor_address_compatibility();
  test_typed_preset_address_is_written_as_an_address();
  test_unset_timing_stays_unset();
  test_foreign_file_rejected();
  test_malformed_rejected();
  test_out_of_range_value_rejected();
  test_console_snapshot_round_trip();
  test_patch_survives_save_and_load();
  test_load_replaces_console_patch();
  test_patch_line_needs_universe_and_address();
  test_fixture_type_survives_save_and_load();
  test_cue_attributes_survive_save_and_load();
  test_cue_labels_survive_save_and_load();
  test_cue_label_for_missing_cue_is_refused();
  test_non_numeric_record_fields_are_refused_not_thrown();
  test_preset_label_address_form_and_bounds();
  test_channel_attributes_survive_save_and_load();
  std::cout << "all show-save tests passed\n";
  return 0;
}
