#include "gma2/container.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <utility>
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
}
