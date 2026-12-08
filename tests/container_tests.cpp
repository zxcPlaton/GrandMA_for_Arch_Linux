#include "gma2/container.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <zlib.h>
namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F> void rejects(F action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}require(failed,"Invalid input unexpectedly accepted");}
std::vector<std::byte> make_header(std::uint32_t version){
 std::vector<std::byte> b{std::byte{'M'},std::byte{'A'},std::byte{' '},std::byte{'D'},std::byte{'A'},std::byte{'T'},std::byte{'A'},std::byte{0}};
 for(unsigned i=0;i<4;i++)b.push_back(static_cast<std::byte>((version>>(8*i))&255));
 return b;
}
void write(const std::filesystem::path& file,std::span<const std::byte> b){std::ofstream out(file,std::ios::binary);out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));require(static_cast<bool>(out),"Fixture write failed");}
void gzip(const std::filesystem::path& file,std::span<const std::byte> b){gzFile f=gzopen(file.c_str(),"wb");require(f!=nullptr,"gzopen failed");const int count=gzwrite(f,b.data(),static_cast<unsigned>(b.size()));const int close=gzclose(f);require(count==static_cast<int>(b.size())&&close==Z_OK,"Fixture gzip failed");}
}
int main(){
 const auto dir=std::filesystem::temp_directory_path()/("gma2-container-tests-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 std::filesystem::create_directory(dir);
 try{
  auto modern=make_header(0x03093f0bU);
  auto v=gma2::parse_header(modern);require(v.text()=="3.9.63.11"&&!v.legacy_encoding,"Modern version mismatch");
  auto legacy=make_header((2U<<16U)|963U);v=gma2::parse_header(legacy);require(v.text()=="2.9.63.0"&&v.legacy_encoding,"Legacy normalization mismatch");
  for(std::size_t i=0;i<12;i++)rejects([&]{(void)gma2::parse_header(std::span(modern).first(i));});
  auto bad=modern;bad[7]=std::byte{1};rejects([&]{(void)gma2::parse_header(bad);});
  // Envelope round-trip: the writer must copy the body, not rebuild it. A writer that
  // modelled records would drop every record it does not understand.
  {
    gma2::Container original;
    original.version = gma2::Version{3, 9, 60, 38, false};
    original.gzip = true;
    original.bytes.assign({std::byte{'M'}, std::byte{'A'}, std::byte{' '},
                           std::byte{'D'}, std::byte{'A'}, std::byte{'T'},
                           std::byte{'A'}, std::byte{0},
                           std::byte{0x26}, std::byte{0x3C}, std::byte{0x09},
                           std::byte{0x03}});
    for (int i = 0; i < 4096; ++i)
      original.bytes.push_back(static_cast<std::byte>(i % 251));
    const auto out = dir / "roundtrip.show.gz";
    gma2::write_container(out, original);
    const auto back = gma2::read_container(out);
    require(back.bytes == original.bytes, "Envelope round-trip changed the body");
    require(back.version.text() == "3.9.60.38", "Envelope round-trip changed the version");
    require(back.gzip, "Envelope round-trip lost gzip");
    // The legacy encoding must not come back as a modern one.
    require(gma2::encode_version_word(gma2::Version{3, 9, 0, 0, true}) == 309U,
            "Legacy version encode mismatch");
    auto mismatched = original;
    mismatched.version.major = 4;
    rejects([&] { gma2::write_container(dir / "bad.show.gz", mismatched); });
  }
  // Same-length string replacement, then a container rewrite.
  //
  // This is the only kind of native edit the format allows without rewriting subsequent
  // record offsets, so it is also the one that must not regress. The offset used is the
  // first TEXT byte, not the length prefix -- getting that backwards is what my first
  // version did, and it silently decoded 'Old ' as a length of 0x20646c4f.
  {
    gma2::Container original;
    original.version = gma2::Version{3, 9, 60, 38, false};
    original.gzip = true;
    original.bytes.assign(64, std::byte{0});
    auto edited = original;
    // Body layout: 12 header bytes, then 4 length bytes, then the text.
    const std::string text = "Old Show";
    const std::size_t text_offset = 16;
    require(edited.bytes.size() > text_offset + text.size(), "fixture too small");
    for (std::size_t k = 0; k < 4; ++k)
      edited.bytes[text_offset - 4 + k] =
          static_cast<std::byte>(static_cast<unsigned char>(
              (static_cast<std::uint32_t>(text.size()) >> (k * 8U)) & 0xFFU));
    for (std::size_t k = 0; k < text.size(); ++k)
      edited.bytes[text_offset + k] =
          static_cast<std::byte>(static_cast<unsigned char>(text[k]));

    require(gma2::replace_string_in_place(edited, text_offset, "OLD SHOW"),
            "replacement refused");
    std::string seen;
    for (std::size_t k = 0; k < text.size(); ++k)
      seen.push_back(static_cast<char>(
          std::to_integer<unsigned char>(edited.bytes[text_offset + k])));
    require(seen == "OLD SHOW", "text was not replaced");

    // A different length must be refused: it would invalidate every later record offset.
    // "TOO LONG" was my first choice and it is 8 bytes, the same as "Old Show", so the
    // call was correctly ACCEPTED and the test blamed the code for my arithmetic.
    rejects([&] { gma2::replace_string_in_place(edited, text_offset, "TOO LONGER"); });
    rejects([&] { gma2::replace_string_in_place(edited, text_offset, "SHORT"); });
    // An offset with no length prefix, and one past the end, must both be refused.
    rejects([&] { gma2::replace_string_in_place(edited, 2, "AB"); });
    rejects([&] {
      gma2::replace_string_in_place(edited, edited.bytes.size() + 8, "AB");
    });
  }
  // Resizing a string must move every absolute endpoint at or after the edit, and none
  // before it, while leaving every other record byte-identical.
  //
  // Endpoints are EIGHT bytes here, not four: the width comes from the version word, and
  // 3.9.60.38 is modern. My first version of this test wrote 4-byte endpoints against a
  // modern version -- the fixture was wrong, not the code.
  {
    gma2::Container c;
    c.version = gma2::Version{3, 9, 60, 38, false};
    c.gzip = false;
    c.bytes.assign({std::byte{'M'}, std::byte{'A'}, std::byte{' '}, std::byte{'D'},
                    std::byte{'A'}, std::byte{'T'}, std::byte{'A'}, std::byte{0},
                    std::byte{0x26}, std::byte{0x3C}, std::byte{0x09}, std::byte{0x03}});
    const auto put = [&](std::uint64_t v, unsigned n) {
      for (unsigned k = 0; k < n; ++k)
        c.bytes.push_back(static_cast<std::byte>((v >> (k * 8U)) & 0xFFU));
    };
    const auto put32 = [&](std::uint32_t v) { put(v, 4); };
    // Record 1 at 12: id(4) + endpoint(8) + [len(4) + text(8)]. Ends at 36.
    put32(2);
    put(36, 8);
    put32(8);
    for (const char ch : std::string("Old Show"))
      c.bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(ch)));
    // Record 2 at 36: id(4) + endpoint(8) + payload(4). Ends at 52.
    put32(2);
    put(52, 8);
    put32(0x22222222U);
    require(c.bytes.size() == 52, "fixture size");

    const auto read64 = [&](std::size_t at) {
      std::uint64_t v = 0;
      for (unsigned k = 0; k < 8; ++k)
        v |= static_cast<std::uint64_t>(std::to_integer<unsigned char>(c.bytes[at + k]))
             << (k * 8U);
      return v;
    };
    require(read64(16) == 36U && read64(40) == 52U, "fixture endpoints");

    // Text starts at 28. 'Old Show Now' is 12 bytes, so the growth is 4: record 1 ends 40, record 2 ends 56.
    require(gma2::replace_string_resizing(c, 28, "Old Show Now"), "resize refused");
    require(c.bytes.size() == 56, "container was not resized");
    require(read64(16) == 40U, "record containing the edit did not grow");
    // Record 2 started at 36; its endpoint field was at 40 and moved by the same 4 bytes.
    require(read64(44) == 56U, "a later record's endpoint did not move");

    // Shrinking is symmetric: back to 8 bytes puts everything where it was.
    require(gma2::replace_string_resizing(c, 28, "Old Show"), "shrink refused");
    require(c.bytes.size() == 52, "container was not restored");
    require(read64(16) == 36U && read64(40) == 52U, "shrink is not symmetric");
  }
  std::cout << "ok: the MA DATA envelope round-trips byte for byte\n";

  modern.resize(65548,std::byte{42});
  write(dir/"plain",modern);gzip(dir/"valid.gz",modern);
  const auto plain=gma2::read_container(dir/"plain"),packed=gma2::read_container(dir/"valid.gz");
  require(!plain.gzip&&packed.gzip,"Compression detection mismatch");
  require(plain.bytes==modern&&packed.bytes==modern,"Container bytes not preserved");
  require(packed.version.text()=="3.9.63.11","Version differs after gzip decode");
  rejects([&]{(void)gma2::read_container(dir/"valid.gz",modern.size()-1);});
  rejects([&]{(void)gma2::read_container(dir/"plain",modern.size()-1);});
  rejects([&]{(void)gma2::read_container(dir/"plain",11);});
  rejects([&]{(void)gma2::read_container(dir/"missing");});
  auto bytes=std::vector<char>(std::filesystem::file_size(dir/"valid.gz"));
  {std::ifstream in(dir/"valid.gz",std::ios::binary);in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));}
  bytes[bytes.size()-8]^=1;
  write(dir/"bad-crc.gz",std::as_bytes(std::span(bytes)));
  rejects([&]{(void)gma2::read_container(dir/"bad-crc.gz");});
  bytes.resize(bytes.size()/2);write(dir/"truncated.gz",std::as_bytes(std::span(bytes)));
  rejects([&]{(void)gma2::read_container(dir/"truncated.gz");});
  std::filesystem::remove_all(dir);std::cout<<"Container tests passed: modern/legacy header, truncated/invalid header, raw/gzip byte preservation, limits, missing file, CRC and truncation\n";return 0;
 }catch(const std::exception& e){std::filesystem::remove_all(dir);std::cerr<<e.what()<<'\n';return 1;}
}
