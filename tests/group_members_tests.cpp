// §B4: decoding a GROUP record's fixture list.
//
// The layout was measured on two real shows, but a measured layout needs a test of its own, because
// the failures that matter here are SILENT: a wrong offset yields a plausible array and the pool then
// selects the wrong fixtures. Every case below therefore asserts either the exact fixture list or an
// empty one, never "some numbers came back".
#include "gma2port/show_summary.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

// Builds bytes the way a real class-75 body lays them out: some header, the name text, then a 32-bit
// count and that many 32-bit ids.
std::vector<std::byte> record_with(const std::string& name, const std::vector<std::uint32_t>& ids,
                                  std::size_t header = 52, std::size_t tail = 4) {
  std::vector<std::byte> bytes(header + name.size() + 4 + ids.size() * 4 + tail);
  for (std::size_t i = 0; i < header; ++i)
    bytes[i] = std::byte{0xAB};
  for (std::size_t i = 0; i < name.size(); ++i)
    bytes[header + i] = static_cast<std::byte>(static_cast<unsigned char>(name[i]));
  std::size_t p = header + name.size();
  const auto put = [&](std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
      bytes[p + static_cast<std::size_t>(i)] =
          static_cast<std::byte>((v >> (8 * i)) & 0xFFu);
    }
    p += 4;
  };
  put(static_cast<std::uint32_t>(ids.size()));
  for (const auto id : ids)
    put(id);
  return bytes;
}

} // namespace

int main() {
  // The exact case a real show produces: group "RGB row 4" with four fixtures. The header size is
  // deliberately NOT 52 here, so a decoder that hardcoded the measured offset fails this test.
  {
    const std::string name = "RGB row 4";
    const auto bytes = record_with(name, {49u, 50u, 51u, 52u}, 61);
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), name);
    check(got == std::vector<int>({49, 50, 51, 52}),
          "a group whose name sits at a non-52 header still yields its fixtures in order");
  }
  // Order matters: a group is an ordered selection and the command line replays it in that order.
  {
    const std::string name = "RGB row1";
    const auto bytes = record_with(name, {36u, 42u, 43u, 38u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), name);
    check(got == std::vector<int>({36, 42, 43, 38}), "the show's own order is preserved, not sorted");
  }
  // A record whose array runs past its end must NOT be truncated to a shorter plausible list: a group
  // missing its last fixtures is a selection the user did not ask for.
  {
    const std::string name = "All";
    const auto bytes = record_with(name, {14u, 15u, 16u});
    // The last id's final byte must be outside the record: cut one byte off the array itself, not the
    // tail, otherwise the array still fits and the case tests nothing.
    const auto got =
        gma2port::decode_group_members(bytes, 0, bytes.size() - 5, name);
    check(got.empty(), "an id array that does not fit inside the record yields nothing");
  }
  // A count claiming more ids than the record can hold.
  {
    auto bytes = record_with("spot", {24u, 25u});
    // overwrite the count with 900
    const std::size_t p = 52 + 4;
    for (int i = 0; i < 4; ++i)
      bytes[p + static_cast<std::size_t>(i)] =
          static_cast<std::byte>((900u >> (8 * i)) & 0xFFu);
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "spot");
    check(got.empty(), "an impossible count is refused rather than read out of bounds");
  }
  // Zero is a legal "no fixtures" answer and must not become a one-element list containing garbage.
  {
    const auto bytes = record_with("empty", {});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "empty");
    check(got.empty(), "a group with no ids yields an empty list");
  }
  // An id of 0 is not a fixture number; accepting it would select a phantom fixture.
  {
    const auto bytes = record_with("bogus", {0u, 7u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "bogus");
    check(got.empty(), "an id of 0 invalidates the list instead of selecting fixture 0");
  }
  // A name that is not inside the payload at all: the record is not a group body in the shape we know.
  {
    const auto bytes = record_with("Real", {1u, 2u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "NotPresent");
    check(got.empty(), "a name absent from the payload yields nothing");
  }
  // An empty name must not match at offset 0 and then read the header as a count.
  {
    const auto bytes = record_with("x", {1u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "");
    check(got.empty(), "an empty name is refused before it can match everything");
  }

  if (failures == 0)
    std::printf("ok: group membership is decoded only when the whole array fits, in the show's order\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
