#include "gma2port/executor.hpp"

#include <cassert>
#include <iostream>

namespace {

std::vector<std::string> seqs(int n) {
  std::vector<std::string> v;
  for (int i = 1; i <= n; ++i)
    v.push_back("SEQ " + std::to_string(i));
  return v;
}

void test_assign_one_per_sequence() {
  gma2port::ExecutorBank bank;
  bank.assign_sequences(seqs(3));
  assert(bank.size() == 3);
  assert(bank.executors()[0].label == "SEQ 1");
  assert(bank.fader(0) == 1.0); // newly assigned executors start at full
  std::cout << "ok: one executor per sequence, starting at full\n";
}

void test_factory_and_physical_domains() {
  using namespace gma2port;
  ExecutorBank bank;
  bank.new_show();
  assert(bank.addressing()==ExecutorAddressing::Physical);
  assert(bank.size()==ExecutorBank::kPhysicalPageSize);
  for (std::size_t n=0; n<bank.size(); ++n) {
    const auto& e=bank.executors()[n];
    assert(e.number==static_cast<int>(n+1) && e.sequence==0 && e.label.empty() && !e.button_on);
  }
  for (const int printed : {1,15,16,30,101,115,116,130,201,216,220}) {
    const auto i=bank.display_slot(0,printed);
    assert(i && *i==static_cast<std::size_t>(printed-1));
    assert(bank.command_slot(printed)==*i && bank.command_number(*i)==printed);
  }
  assert(!bank.display_slot(0,100) && !bank.display_slot(1,201));
  assert(!bank.has_saved_slot(0) && !bank.has_saved_slot(200));
  assert(bank.combine({{{5,75}}}).empty());
  assert(bank.make_physical_page_available(1) && bank.display_slot(1,201)==420);
  assert(!bank.make_physical_page_available(9999) && bank.size()==440);
  assert(!bank.has_saved_slot(420));
  assert(!bank.display_slot(static_cast<std::size_t>(-1),1));
  assert(bank.assign_sequence(*bank.display_slot(0,201),7));
  assert(bank.sequence_of(0)==0 && bank.sequence_of(100)==0 && bank.sequence_of(200)==7);
  assert(bank.has_saved_slot(200));
  assert(bank.assign_sequence(200, 1) && bank.executors()[200].label=="SEQ 1");
  assert(bank.combine({{{5,75}}}).at(5)==75);
  assert(bank.clear_assignment(200) && bank.executors()[200].label.empty());

  // Native input is a verified compact 201..220 domain per page. Do not
  // mirror imported assignments onto fader 1 or button 101.
  bank.restore_slots(std::vector<Executor>(60),ExecutorAddressing::NativeButtons);
  assert(!bank.display_slot(0,1) && !bank.display_slot(0,101));
  assert(bank.display_slot(0,201)==0 && bank.display_slot(1,220)==49);
  assert(bank.command_slot(231)==30 && bank.command_number(30)==231);
  assert(bank.command_slot(221)==ExecutorBank::kInvalidSlot);
  // An old independent show retains its old 201 alias and 30-wide paging.
  bank.restore_slots(std::vector<Executor>(60));
  assert(bank.command_slot(201)==0 && bank.command_slot(1)==0 && bank.display_slot(1,1)==30);
  std::cout << "ok: empty physical domains, selected and assigned controls cannot alias; legacy/native maps retained\n";
}

void test_fader_scales_output() {
  gma2port::ExecutorBank bank;
  bank.assign_sequences(seqs(1));
  std::vector<std::map<int, double>> outs{{{1, 100.0}}};

  assert(bank.combine(outs).at(1) == 100.0);
  bank.set_fader(0, 0.5);
  assert(bank.combine(outs).at(1) == 50.0);
  bank.set_fader(0, 0.0);
  assert(bank.combine(outs).at(1) == 0.0);
  std::cout << "ok: the fader scales the sequence output\n";
}

void test_fader_clamped() {
  gma2port::ExecutorBank bank;
  bank.assign_sequences(seqs(1));
  bank.set_fader(0, 5.0);
  assert(bank.fader(0) == 1.0);
  bank.set_fader(0, -3.0);
  assert(bank.fader(0) == 0.0);
  std::cout << "ok: the fader is clamped to 0..1\n";
}

// Releasing a flash must restore the user's level, not black out the executor.
void test_flash_restores_previous_level() {
  gma2port::ExecutorBank bank;
  bank.assign_sequences(seqs(1));
  bank.set_fader(0, 0.4);
  bank.set_flash(0, true);
  assert(bank.fader(0) == 1.0);
  bank.set_flash(0, false);
  assert(bank.fader(0) == 0.4);
  std::cout << "ok: flash restores the previous fader level on release\n";
}

// Two executors on the same fixture combine as HTP (brightest wins).
void test_htp_combine() {
  gma2port::ExecutorBank bank;
  bank.assign_sequences(seqs(2));
  bank.set_fader(0, 1.0);
  bank.set_fader(1, 0.5);
  std::vector<std::map<int, double>> outs{{{1, 100.0}}, {{1, 100.0}}};
  assert(bank.combine(outs).at(1) == 100.0); // max(100, 50)
  std::cout << "ok: executors combine HTP\n";
}

void test_out_of_range_ignored() {
  gma2port::ExecutorBank bank;
  bank.assign_sequences(seqs(1));
  bank.set_fader(99, 0.0);
  bank.set_flash(99, true);
  assert(bank.size() == 1);
  assert(bank.fader(99) == 0.0);
  std::cout << "ok: out-of-range executor index is ignored\n";
}

} // namespace

int main() {
  test_assign_one_per_sequence();
  test_factory_and_physical_domains();
  test_fader_scales_output();
  test_fader_clamped();
  test_flash_restores_previous_level();
  test_htp_combine();
  test_out_of_range_ignored();
  std::cout << "all executor tests passed\n";
  return 0;
}
