#include "gma2/show_file.hpp"
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace gma2 {
namespace {

// Recovered string primitive (gma2onpc.exe 140339300): a 32-bit little-endian
// byte length followed by exactly that many bytes. A nonpositive length means
// null; a high-byte 'S' marker is stripped. This is the authoritative grammar,
// so it is preferred over heuristic run scanning.
std::vector<PayloadString> scan_length_prefixed(std::span<const std::byte> data,
                                                std::size_t begin, std::size_t end) {
  std::vector<PayloadString> out;
  constexpr std::uint32_t kMaxString = 4096;
  for (std::size_t i = begin; i + 4 <= end; ++i) {
    const std::uint32_t len = static_cast<std::uint32_t>(data[i]) |
                              (static_cast<std::uint32_t>(data[i + 1]) << 8U) |
                              (static_cast<std::uint32_t>(data[i + 2]) << 16U) |
                              (static_cast<std::uint32_t>(data[i + 3]) << 24U);
    if (len == 0 || len > kMaxString)
      continue;
    if (i + 4 + len > end)
      continue;
    std::string text;
    text.reserve(len);
    bool clean = true;
    for (std::uint32_t k = 0; k < len; ++k) {
      const auto ch = static_cast<unsigned char>(data[i + 4 + k]);
      // Stored identifiers are inert text: printable ASCII or UTF-8 bytes.
      if (ch == 0 || (ch < 0x20 && ch != '\t')) {
        clean = false;
        break;
      }
      text.push_back(static_cast<char>(ch));
    }
    if (!clean)
      continue;
    const bool has_letter = std::any_of(text.begin(), text.end(), [](char ch) {
      return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
    });
    if (!has_letter)
      continue;
    const auto high = static_cast<std::size_t>(
        std::count_if(text.begin(), text.end(),
                      [](char ch) { return static_cast<unsigned char>(ch) >= 0x80; }));
    if (high * 4 > text.size())
      continue;
    out.push_back({i + 4, len, std::move(text), false});
    i += 3 + len; // skip the field we just consumed
  }
  return out;
}

} // namespace

std::vector<PayloadString> extract_payload_strings(std::span<const std::byte> data,
                                                   std::size_t begin, std::size_t end,
                                                   std::size_t min_length) {
  if (begin > end || end > data.size())
    throw std::runtime_error("Payload string scan range is outside the show data");
  if (min_length == 0)
    throw std::runtime_error("Minimum string length must be positive");

  // The recovered length-prefixed grammar is authoritative. Heuristic run
  // scanning is deliberately NOT used as a fallback: it invents strings from
  // binary noise (verified by the sanitizer run, which caught a truncated
  // field being "recovered" as junk). If a payload has no valid fields, it has
  // no fields.
  auto found = scan_length_prefixed(data, begin, end);
  std::erase_if(found, [&](const PayloadString& s) { return s.byte_length < min_length; });
  return found;
}

ShowFile open_show(const std::filesystem::path& file) {
  const auto container = read_container(file);
  const auto roots = index_show_roots(container);

  ShowFile show{container.version, container.gzip, container.bytes.size(), {}};
  show.objects.reserve(roots.size());
  const std::span<const std::byte> data(container.bytes);
  for (const auto& r : roots) {
    ShowObject obj{r.class_id, r.header_offset, r.payload_offset, r.end_offset, {}};
    obj.strings = extract_payload_strings(data, r.payload_offset, r.end_offset);
    show.objects.push_back(std::move(obj));
  }
  return show;
}

} // namespace gma2
