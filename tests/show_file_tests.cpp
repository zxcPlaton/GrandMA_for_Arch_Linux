#include "gma2/show_file.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<std::byte> bytes_of(const std::string& s) {
  std::vector<std::byte> out;
  out.reserve(s.size());
  for (const char c : s)
    out.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  return out;
}

void append_u32(std::vector<std::byte>& v, std::uint32_t x) {
  for (int i = 0; i < 4; ++i)
    v.push_back(static_cast<std::byte>((x >> (8 * i)) & 0xffU));
}

// --- length-prefixed string grammar (gma2onpc.exe 140339300) ---------------

void test_reads_simple_field() {
  std::vector<std::byte> data;
  append_u32(data, 6);
  const auto text = bytes_of("Dimmer");
  data.insert(data.end(), text.begin(), text.end());

  const auto found = gma2::extract_payload_strings(data, 0, data.size());
  assert(found.size() == 1);
  assert(found[0].text == "Dimmer");
  assert(found[0].byte_length == 6);
  assert(found[0].offset == 4);
  std::cout << "ok: length-prefixed field is read\n";
}

void test_skips_zero_length() {
  std::vector<std::byte> data;
  append_u32(data, 0);
  const auto found = gma2::extract_payload_strings(data, 0, data.size());
  assert(found.empty());
  std::cout << "ok: zero length is a null string, not an empty one\n";
}

void test_skips_truncated_field() {
  std::vector<std::byte> data;
  append_u32(data, 100); // claims 100 bytes
  const auto text = bytes_of("short");
  data.insert(data.end(), text.begin(), text.end());

  const auto found = gma2::extract_payload_strings(data, 0, data.size());
  assert(found.empty());
  std::cout << "ok: truncated field is rejected\n";
}

void test_rejects_embedded_nul() {
  std::vector<std::byte> data;
  append_u32(data, 5);
  data.push_back(std::byte{'a'});
  data.push_back(std::byte{0});
  data.push_back(std::byte{'b'});
  data.push_back(std::byte{'c'});
  data.push_back(std::byte{'d'});

  const auto found = gma2::extract_payload_strings(data, 0, data.size());
  assert(found.empty());
  std::cout << "ok: field with an embedded NUL is rejected\n";
}

void test_rejects_binary_high_bytes() {
  std::vector<std::byte> data;
  append_u32(data, 8);
  for (int i = 0; i < 8; ++i)
    data.push_back(static_cast<std::byte>(0xC0 + i));

  const auto found = gma2::extract_payload_strings(data, 0, data.size());
  assert(found.empty());
  std::cout << "ok: mostly high-byte field is treated as binary\n";
}

void test_multiple_fields_in_sequence() {
  std::vector<std::byte> data;
  append_u32(data, 3);
  for (const char c : std::string("abc"))
    data.push_back(static_cast<std::byte>(c));
  append_u32(data, 4);
  for (const char c : std::string("Wing"))
    data.push_back(static_cast<std::byte>(c));

  const auto found = gma2::extract_payload_strings(data, 0, data.size());
  assert(found.size() == 2);
  assert(found[0].text == "abc");
  assert(found[1].text == "Wing");
  std::cout << "ok: consecutive fields are all found\n";
}

void test_rejects_bad_range() {
  const auto data = bytes_of("xxxx");
  bool threw = false;
  try {
    (void)gma2::extract_payload_strings(data, 0, data.size() + 10);
  } catch (const std::runtime_error&) {
    threw = true;
  }
  assert(threw);
  std::cout << "ok: out-of-range payload is rejected\n";
}

// --- real show files, when supplied ---------------------------------------

void test_real_show(const std::string& path) {
  const auto show = gma2::open_show(path);
  assert(!show.objects.empty());
  assert(show.uncompressed_bytes > 0);

  std::size_t with_text = 0;
  for (const auto& o : show.objects)
    if (!o.strings.empty())
      ++with_text;
  assert(with_text > 0);

  std::cout << "ok: " << path << " -> " << show.objects.size() << " objects, " << with_text
            << " with text, version " << show.version.text() << "\n";
}

} // namespace

int main(int argc, char** argv) {
  test_reads_simple_field();
  test_skips_zero_length();
  test_skips_truncated_field();
  test_rejects_embedded_nul();
  test_rejects_binary_high_bytes();
  test_multiple_fields_in_sequence();
  test_rejects_bad_range();

  for (int i = 1; i < argc; ++i)
    test_real_show(argv[i]);

  std::cout << "all show-file tests passed\n";
  return 0;
}
