#include "gma2port/executor.hpp"

#include <cassert>
#include <iostream>

namespace {

std::vector<gma2port::PoolItem> seqs(int n) {
  std::vector<gma2port::PoolItem> v;
  for (int i = 1; i <= n; ++i)
    v.push_back({"", "SEQ " + std::to_string(i), false});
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
  test_fader_scales_output();
  test_fader_clamped();
  test_flash_restores_previous_level();
  test_htp_combine();
  test_out_of_range_ignored();
  std::cout << "all executor tests passed\n";
  return 0;
}
