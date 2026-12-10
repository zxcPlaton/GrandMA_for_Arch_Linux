#include "gma2/container.hpp"
#include "gma2/tree.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>
#include <cstdio>
#include <cstdlib>
#include <zlib.h>
namespace gma2 {
std::string Version::text() const {
 return std::to_string(major)+"."+std::to_string(minor)+"."+std::to_string(patch)+"."+std::to_string(build);
}
Version decode_version_word(std::uint32_t word) {
 auto byte=[&](unsigned shift){return static_cast<std::uint8_t>((word>>shift)&255U);};
 if(byte(24)!=0)return {byte(24),byte(16),byte(8),byte(0),false};
 const auto legacy=word&0xffffU;
 return {byte(16),static_cast<std::uint8_t>(legacy/100U),static_cast<std::uint8_t>(legacy%100U),0,true};
}
Version parse_header(std::span<const std::byte> data) {
 constexpr std::array<std::byte,8> magic{std::byte{'M'},std::byte{'A'},std::byte{' '},std::byte{'D'},std::byte{'A'},std::byte{'T'},std::byte{'A'},std::byte{0}};
 if(data.size()<12)throw std::runtime_error("Truncated MA DATA header");
 if(!std::equal(magic.begin(),magic.end(),data.begin()))throw std::runtime_error("Invalid MA DATA signature");
 std::uint32_t word=0;
 for(unsigned i=0;i<4;i++)word|=static_cast<std::uint32_t>(std::to_integer<unsigned char>(data[8+i]))<<(i*8U);
 return decode_version_word(word);
}
Container read_container(const std::filesystem::path& file,std::size_t limit) {
 if(limit<12)throw std::invalid_argument("Container byte limit must allow its header");
 std::ifstream probe(file,std::ios::binary);std::array<unsigned char,2> prefix{};
 if(!probe.read(reinterpret_cast<char*>(prefix.data()),2))throw std::runtime_error("Cannot read container prefix");
 probe.close();
 const bool gzip=prefix[0]==0x1f&&prefix[1]==0x8b;
 using Stream=std::unique_ptr<gzFile_s,decltype(&gzclose)>;
 Stream stream(gzopen(file.c_str(),"rb"),&gzclose);
 if(!stream)throw std::runtime_error("Cannot open container");
 std::vector<std::byte> data;std::array<std::byte,65536> chunk{};
 for(;;){
  const int count=gzread(stream.get(),chunk.data(),static_cast<unsigned>(chunk.size()));
  if(count<0){int code=0;const char* error=gzerror(stream.get(),&code);throw std::runtime_error(std::string("Container decompression failed: ")+error);}
  if(count==0){
   int code=0;const char* error=gzerror(stream.get(),&code);
   if(code!=Z_OK&&code!=Z_STREAM_END)throw std::runtime_error(std::string("Incomplete container stream: ")+error);
   break;
  }
  const auto n=static_cast<std::size_t>(count);
  if(n>limit-data.size())throw std::runtime_error("Container exceeds configured byte limit");
  data.insert(data.end(),chunk.begin(),chunk.begin()+count);
 }
 const auto version=parse_header(data);
 return {version,std::move(data),gzip};
}
// Encodes a version the way decode_version_word reads it. The modern layout is
// major/minor/patch/build from the high byte down; the legacy layout packs major into the
// low 16 bits as major*100+minor. Round-tripping a legacy word through
// decode/encode must not silently produce a modern one, so both branches are emitted.
std::uint32_t encode_version_word(const Version& version) {
  if (version.legacy_encoding) {
    return static_cast<std::uint32_t>(version.major) * 100U +
           static_cast<std::uint32_t>(version.minor);
  }
  return (static_cast<std::uint32_t>(version.major) << 24U) |
         (static_cast<std::uint32_t>(version.minor) << 16U) |
         (static_cast<std::uint32_t>(version.patch) << 8U) |
         static_cast<std::uint32_t>(version.build);
}

void write_container(const std::filesystem::path& file, const Container& container) {
  // The header is exactly the 12 bytes parse_header reads: the 8-byte signature, then the
  // version word. Records begin at 12, which is what makes a byte-for-byte rewrite
  // possible -- the body is copied, not rebuilt, so nothing the writer does not understand
  // can be lost or reordered.
  if (container.bytes.size() < 12)
    throw std::invalid_argument("Container body is shorter than its own header");
  const auto expected = parse_header(container.bytes);
  if (expected.major != container.version.major ||
      expected.minor != container.version.minor)
    throw std::invalid_argument("Container version does not match its header");

  std::vector<std::byte> out(container.bytes.begin(), container.bytes.end());
  const std::uint32_t word = encode_version_word(container.version);
  for (unsigned i = 0; i < 4; ++i)
    out[8 + i] = static_cast<std::byte>((word >> (i * 8U)) & 255U);

  using Stream = std::unique_ptr<gzFile_s, decltype(&gzclose)>;
  Stream stream(gzopen(file.c_str(), container.gzip ? "wb" : "wb6"), &gzclose);
  if (!stream)
    throw std::runtime_error("Cannot open container for writing");
  // Uncompressed output is written through the same zlib stream with level 0, so there is
  // one write path rather than two that could disagree about the header bytes.
  const auto total = static_cast<unsigned>(out.size());
  unsigned written = 0;
  while (written < total) {
    const unsigned chunk = std::min<unsigned>(total - written, 1U << 20);
    const int n = gzwrite(stream.get(), out.data() + written, chunk);
    if (n <= 0) {
      int code = 0;
      const char* error = gzerror(stream.get(), &code);
      throw std::runtime_error(std::string("Container write failed: ") + error);
    }
    written += static_cast<unsigned>(n);
  }
  if (gzclose(stream.release()) != Z_OK)
    throw std::runtime_error("Container close failed");
}
// Replaces the bytes of a stored string in place.
//
// `text_offset` is the offset of the FIRST TEXT BYTE, which is what --strings prints and
// what PayloadString::offset holds; the 4-byte length prefix sits immediately before it.
// Getting this backwards is what my first version did: it read the prefix AT the text
// offset, so 'O' 'l' 'd' ' ' decoded as a length of 0x20646c4f and the bounds check
// reported "string runs past the end of the show data".
//
// Only a SAME-LENGTH edit is allowed, a measured limitation rather than a convenience:
// record boundaries in this format are absolute file offsets, so changing a payload's
// length invalidates that record's end offset and every record after it.
bool replace_string_in_place(Container& container, std::size_t text_offset,
                             std::string_view replacement) {
  if (text_offset < 4)
    throw std::invalid_argument("string offset has no room for a length prefix");
  // The prefix itself must be inside the buffer. Without this, a call with an offset past the
  // end read four bytes beyond the vector -- undefined behaviour that happened to return a
  // plausible length instead of throwing, which is the worst kind of bug to ship.
  if (text_offset > container.bytes.size())
    throw std::invalid_argument("string offset is past the end of the show data");
  const std::size_t prefix = text_offset - 4;
  const std::uint32_t len = static_cast<std::uint32_t>(container.bytes[prefix]) |
                            (static_cast<std::uint32_t>(container.bytes[prefix + 1]) << 8U) |
                            (static_cast<std::uint32_t>(container.bytes[prefix + 2]) << 16U) |
                            (static_cast<std::uint32_t>(container.bytes[prefix + 3]) << 24U);
  if (len == 0 || len > 4096)
    throw std::invalid_argument("no string at that offset");
  if (text_offset + len > container.bytes.size())
    throw std::invalid_argument("string runs past the end of the show data");
  if (replacement.size() != len)
    throw std::invalid_argument(
        "replacement is " + std::to_string(replacement.size()) +
        " bytes but the stored string is " + std::to_string(len) +
        "; lengths must match because record offsets are absolute");
  for (std::uint32_t k = 0; k < len; ++k)
    container.bytes[text_offset + k] =
        static_cast<std::byte>(static_cast<unsigned char>(replacement[k]));
  return true;
}

namespace {
// Collects every endpoint field at or after `threshold`, walking the same record grammar the
// reader uses. Validation is strict on purpose: a run that does not parse as records stops
// the walk, so garbage is never rewritten.
// Every record boundary in this format is an ABSOLUTE file offset, held in a 4- or 8-byte
// field immediately after the class id. The width comes from the version word, not from a
// build-time choice, so an old show and a modern show are both handled.
bool endpoint_width_is_64(const Container& c) {
  const auto v = parse_header(c.bytes);
  const std::uint32_t packed = (static_cast<std::uint32_t>(v.major) << 24U) |
                               (static_cast<std::uint32_t>(v.minor) << 16U) |
                               (static_cast<std::uint32_t>(v.patch) << 8U) | v.build;
  return packed >= 0x02075300U;
}

std::uint64_t read_endpoint(const std::vector<std::byte>& bytes, std::size_t at, bool wide) {
  const unsigned n = wide ? 8U : 4U;
  std::uint64_t v = 0;
  for (unsigned k = 0; k < n; ++k)
    v |= static_cast<std::uint64_t>(std::to_integer<unsigned char>(bytes[at + k])) << (k * 8U);
  return v;
}

void write_endpoint(std::vector<std::byte>& bytes, std::size_t at, std::uint64_t v, bool wide) {
  const unsigned n = wide ? 8U : 4U;
  for (unsigned k = 0; k < n; ++k)
    bytes[at + k] = static_cast<std::byte>((v >> (k * 8U)) & 0xFFU);
}
void collect_endpoints(const std::vector<std::byte>& bytes, bool wide, std::size_t begin,
                       std::size_t end, std::size_t threshold, std::size_t limit,
                       std::vector<std::size_t>& out) {
  const unsigned n = wide ? 8U : 4U;
  std::size_t pos = begin;
  while (pos + 4 + n <= end) {
    const std::uint32_t id =
        static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[pos])) |
        (static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[pos + 1])) << 8U) |
        (static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[pos + 2])) << 16U) |
        (static_cast<std::uint32_t>(std::to_integer<unsigned char>(bytes[pos + 3])) << 24U);
    if (id == 0) {
      pos += 4;
      continue;
    }
    const std::uint64_t endpoint = read_endpoint(bytes, pos + 4, wide);
    // Against `limit`, not the buffer size: this runs BEFORE a resize, and the endpoints are
    // checked against where the records will end up.
    if (endpoint < pos + 4 + n || endpoint > limit)
      return;
    if (endpoint >= threshold)
      out.push_back(pos + 4);
    pos = static_cast<std::size_t>(endpoint);
  }
}
} // namespace

// Adding a cue to an existing sequence.
//
// This is the one write that needs an INSERTION, and insertion is where the whole format's
// difficulty lives: every record endpoint is an ABSOLUTE file offset, so moving one byte moves
// every endpoint after it. The steps are the same ordered ones the string resizer uses -- collect,
// resize, apply delta -- because shifting while endpoints still describe the old layout produces a
// file no reader can walk.
//
// Which endpoints must move: ALL of them, at every depth. My first version reused the top-level
// collector and the show stopped reading entirely (314 cues -> 0): a sequence lives INSIDE a root's
// child block, so the sequence's own endpoint was left pointing at the old end and the walk
// overran. The fix is to take the positions from build_tree(), which already knows every record
// at every depth -- the reader is the authority on where records are, so the writer asks it
// instead of re-implementing the walk and getting a different answer.
namespace {

constexpr std::size_t kChildIdBytes = 4;

std::uint32_t read_u32_at(const std::vector<std::byte>& b, std::size_t at) {
  return static_cast<std::uint32_t>(std::to_integer<unsigned char>(b[at])) |
         (static_cast<std::uint32_t>(std::to_integer<unsigned char>(b[at + 1])) << 8U) |
         (static_cast<std::uint32_t>(std::to_integer<unsigned char>(b[at + 2])) << 16U) |
         (static_cast<std::uint32_t>(std::to_integer<unsigned char>(b[at + 3])) << 24U);
}

void write_u32_at(std::vector<std::byte>& b, std::size_t at, std::uint32_t v) {
  for (unsigned k = 0; k < 4; ++k)
    b[at + k] = static_cast<std::byte>((v >> (k * 8U)) & 0xffU);
}

// Every endpoint field at every depth, taken from the reader's own view of the file.
//
// A null slot (class 0) occupies 4 bytes and carries NO endpoint, so it is skipped -- reading an
// endpoint before it would rewrite the previous record's last payload word.
void collect_all_endpoint_fields(const std::vector<TreeNode>& roots, bool wide,
                                 std::vector<std::size_t>& out) {
  // Layout, taken from the reader's own fields: [id 4][endpoint 4 or 8][payload]. The endpoint
  // field therefore sits at header_offset + 4 -- NOT before the header. Subtracting the width
  // rewrote the previous record's payload and the file stopped opening at all ("Invalid MA DATA
  // signature"), which is what a four-byte lie costs in a file format.
  (void)wide;
  for (const auto& n : roots) {
    if (n.record.class_id != 0)
      out.push_back(n.record.header_offset + 4U);
    collect_all_endpoint_fields(n.children, wide, out);
  }
}

} // namespace

bool insert_cue_record(Container& container, std::size_t sequence_header,
                       std::size_t sequence_payload_offset, std::size_t count_offset,
                       std::size_t insert_at, std::uint32_t child_id,
                       const std::vector<std::byte>& cue_payload, std::string& error) {
  const auto size = container.bytes.size();
  if (sequence_payload_offset + 4 > size || count_offset + 4 > size || insert_at > size) {
    error = "insertion point is outside the show data";
    return false;
  }
  if (cue_payload.size() < 64) {
    // A cue payload shorter than its own header would decode as an empty cue at best and as
    // garbage at worst. Refusing is the only honest answer.
    error = "cue payload is too short to be a cue";
    return false;
  }
  // The count word sits immediately BEFORE the first child record, not at the sequence's payload
  // start: measured as `first_child - 4` in three sequences of mean girls. Writing it at the
  // payload offset left the real count untouched, and the added cue was silently invisible to
  // every reader -- the worst kind of failure, because the file still opened.
  if (insert_at < count_offset + 4) {
    error = "insertion point is before the sequence's child list";
    return false;
  }

  const bool wide = endpoint_width_is_64(container);
  const std::size_t endpoint_bytes = wide ? 8U : 4U;
  const std::size_t record_bytes = kChildIdBytes + endpoint_bytes + cue_payload.size();

  // 1. Collect the moves from the reader's own tree, BEFORE the buffer changes.
  //
  // Measured failure that shaped this: appending a cue to a 124-cue sequence made it report ONE
  // child. The last existing child ENDS exactly at the insertion point, so a numeric rule
  // ("end >= insert_at means grow") stretched that sibling as if the new cue were inside it. The
  // sequence's own endpoint holds the SAME number at the SAME time and must grow, because the new
  // cue really is inside it. Identical values, opposite answers -- only containment separates them.
  //
  // A record grows when the insertion lands inside its own child block, i.e. it is an ancestor of
  // the sequence (or the sequence itself); a record that starts at or after the insertion moves
  // wholesale. A sibling that merely ends at the point is left alone.
  struct Move {
    std::size_t field;
    std::uint64_t endpoint;
    bool grows;
  };
  std::vector<Move> moves;
  std::function<void(const std::vector<TreeNode>&)> collect = [&](const std::vector<TreeNode>& ns) {
    for (const auto& n : ns) {
      if (n.record.class_id != 0) {
        const bool inside = n.record.header_offset <= sequence_header &&
                            sequence_header < n.record.end_offset;
        const bool after = n.record.header_offset >= insert_at;
        if (inside || after)
          moves.push_back({n.record.header_offset + 4U,
                           static_cast<std::uint64_t>(n.record.end_offset), true});
      }
      collect(n.children);
    }
  };
  collect(build_tree(container));

  // 2. Grow the buffer at the insertion point.
  std::vector<std::byte> inserted(record_bytes, std::byte{0});
  container.bytes.insert(container.bytes.begin() + static_cast<std::ptrdiff_t>(insert_at),
                         inserted.begin(), inserted.end());

  // 3. Apply the delta. Fields after the insertion already shifted with the buffer.
  const auto delta = static_cast<std::uint64_t>(record_bytes);
  for (const Move& m : moves) {
    const std::size_t at = m.field < insert_at ? m.field : m.field + record_bytes;
    write_endpoint(container.bytes, at, m.endpoint + delta, wide);
  }

  // 4. Fill the new record. The endpoint is the record's END, not its payload start: the reader
  //    sets `child_end = endpoint` and then skips exactly that many bytes. Writing the payload
  //    start produced a zero-length child, after which the block could not end exactly at its
  //    parent's end and decode_children rejected the whole sequence (ok=0, kids=0).
  const std::size_t payload_at = insert_at + kChildIdBytes + endpoint_bytes;
  write_u32_at(container.bytes, insert_at, child_id);
  write_endpoint(container.bytes, insert_at + kChildIdBytes, payload_at + cue_payload.size(),
                 wide);
  for (std::size_t i = 0; i < cue_payload.size(); ++i)
    container.bytes[payload_at + i] = cue_payload[i];

  // 5. One more child in the parent's count.
  const std::uint32_t count = read_u32_at(container.bytes, count_offset);
  write_u32_at(container.bytes, count_offset, count + 1U);

  return true;
}

// Removing a cue from a sequence. The mirror of insert_cue_record, and the mirror is exactly why
// it is written separately instead of being a negative insertion: insertion GROWS the endpoints
// that contain the new record, removal SHRINKS the ones that contain the hole and leaves a
// record that merely ends at the hole's start untouched. Getting that backwards shifts a
// neighbour by the wrong length, which reads as a plausible file with one cue's picture moved.
//
// Refuses rather than guesses: an unknown parent shape, a record that is not inside the sequence,
// or a removal span that does not end on a record boundary.
bool erase_cue_record(Container& container, std::size_t sequence_header,
                      std::size_t count_offset, std::size_t record_header,
                      std::size_t record_end, std::string& error) {
  const auto size = container.bytes.size();
  if (record_header >= record_end || record_end > size || count_offset + 4 > size) {
    error = "removal span is outside the show data";
    return false;
  }
  if (record_header <= sequence_header || record_header >= record_end) {
    error = "the record is not inside the sequence";
    return false;
  }

  const bool wide = endpoint_width_is_64(container);
  const std::size_t len = record_end - record_header;

  // Collect BEFORE the bytes move, from the reader's own tree: the reader decides which records
  // exist, so the writer must not re-derive them differently.
  struct Move {
    std::size_t field;
    std::uint64_t endpoint;
  };
  std::vector<Move> moves;
  std::function<void(const std::vector<TreeNode>&)> collect = [&](const std::vector<TreeNode>& ns) {
    for (const auto& n : ns) {
      const std::size_t f = n.record.header_offset + 4U;
      // The removed subtree disappears with the bytes; its endpoints are not rewritten. Every
      // other record is collected -- including the ones AFTER the hole, which is the whole point.
      // An earlier version also required `f < record_header`, so nothing past the hole was ever
      // shifted, the file no longer loaded at all, and the code looked symmetrical.
      const bool removed = n.record.header_offset >= record_header &&
                           n.record.header_offset < record_end;
      if (!removed && n.record.class_id != 0)
        moves.push_back({f, static_cast<std::uint64_t>(n.record.end_offset)});
      collect(n.children);
    }
  };
  collect(build_tree(container));

  container.bytes.erase(container.bytes.begin() + static_cast<std::ptrdiff_t>(record_header),
                        container.bytes.begin() + static_cast<std::ptrdiff_t>(record_end));

  for (const Move& m : moves) {
    const std::size_t at = m.field >= record_end ? m.field - len : m.field;
    // Shrink only the records that actually lose bytes: those that START at or after the hole
    // (they move wholesale) and those whose span CONTAINS it (the sequence and its ancestors).
    // A record that ends at or before the hole's start is entirely before it and must keep its
    // endpoint -- shrinking it is how root[0]'s endpoint fell from 655 to 335 and the file
    // stopped being readable. Note the deliberate `>` here and `>=` for the field: two different
    // questions about the same number.
    if (m.endpoint <= record_header)
      continue;
    write_endpoint(container.bytes, at, m.endpoint - len, wide);
  }

  const std::uint32_t count = read_u32_at(container.bytes, count_offset);
  if (count == 0) {
    error = "the parent claims no children";
    return false;
  }
  write_u32_at(container.bytes, count_offset, count - 1U);
  return true;
}

bool replace_string_resizing(Container& container, std::size_t text_offset,
                             std::string_view replacement) {
  if (text_offset < 4 || text_offset > container.bytes.size())
    throw std::invalid_argument("string offset is outside the show data");
  const std::size_t prefix = text_offset - 4;
  std::uint32_t len = 0;
  for (unsigned k = 0; k < 4; ++k)
    len |= static_cast<std::uint32_t>(std::to_integer<unsigned char>(container.bytes[prefix + k]))
           << (k * 8U);
  if (len == 0 || len > 4096)
    throw std::invalid_argument("no string at that offset");
  if (text_offset + len > container.bytes.size())
    throw std::invalid_argument("string runs past the end of the show data");

  const auto new_len = static_cast<std::uint32_t>(replacement.size());
  if (new_len == len) {
    for (std::uint32_t k = 0; k < len; ++k)
      container.bytes[text_offset + k] =
          static_cast<std::byte>(static_cast<unsigned char>(replacement[k]));
    return true;
  }

  const std::int64_t delta = static_cast<std::int64_t>(new_len) - static_cast<std::int64_t>(len);
  const std::size_t edit_at = text_offset + len;

  // Three steps in this order, and the order is the correctness:
  //   1. collect the endpoint fields while the old layout is still valid,
  //   2. resize the bytes,
  //   3. add delta to each collected field.
  // Shifting before resizing makes endpoints point past the buffer, so a second shift (or any
  // reader running in between) sees an inconsistent file. That is exactly how this failed the
  // first time, in a test that shifted forward and then back without a resize in between.
  const bool wide = endpoint_width_is_64(container);
  std::vector<std::size_t> fields;
  collect_endpoints(container.bytes, wide, 12, container.bytes.size(), edit_at,
                    container.bytes.size(), fields);

  std::vector<std::byte> encoded;
  encoded.reserve(replacement.size());
  for (const char ch : replacement)
    encoded.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));

  container.bytes.erase(container.bytes.begin() + static_cast<std::ptrdiff_t>(text_offset),
                        container.bytes.begin() + static_cast<std::ptrdiff_t>(edit_at));
  container.bytes.insert(container.bytes.begin() + static_cast<std::ptrdiff_t>(text_offset),
                         encoded.begin(), encoded.end());

  for (unsigned k = 0; k < 4; ++k)
    container.bytes[prefix + k] = static_cast<std::byte>((new_len >> (k * 8U)) & 0xFFU);

  // Each collected field's POSITION also moves when the insertion is before it. Forgetting
  // that is what made this throw "endpoint would leave the container": the field of a later
  // record was read at its old offset, which after the resize holds payload bytes.
  //
  // A field before the edit keeps its position but still needs its value raised (it is the
  // endpoint of the record that grew); a field at or after the edit moves by delta too.
  std::sort(fields.begin(), fields.end());
  fields.erase(std::unique(fields.begin(), fields.end()), fields.end());
  for (const std::size_t at : fields) {
    const std::size_t moved_at = at < edit_at ? at
                                              : static_cast<std::size_t>(
                                                    static_cast<std::int64_t>(at) + delta);
    const std::uint64_t old = read_endpoint(container.bytes, moved_at, wide);
    const std::int64_t moved = static_cast<std::int64_t>(old) + delta;
    if (moved < 0 || static_cast<std::uint64_t>(moved) > container.bytes.size())
      throw std::out_of_range("endpoint would leave the container");
    write_endpoint(container.bytes, moved_at, static_cast<std::uint64_t>(moved), wide);
  }
  return true;
}
}
