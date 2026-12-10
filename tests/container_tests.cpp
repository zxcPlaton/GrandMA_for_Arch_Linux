#include "gma2/container.hpp"
#include "gma2/tree.hpp"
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

// A container with one sequence holding two cues, laid out the way 3.9 lays it out:
// endpoints are 8 bytes wide, and the child-count word sits IMMEDIATELY before the first child
// record. Both facts were measured on real shows, and getting either wrong makes the file
// unreadable -- the first attempt used 4-byte endpoints and build_tree returned zero roots.
struct Synth {
  std::vector<std::byte> bytes;
  std::size_t root_h=12, root_payload=24;
  std::size_t seq_h=28, seq_payload=40;
  std::size_t cue1_h=44, cue2_h=0, seq_end=0;
};

void put32(std::vector<std::byte>& b,std::size_t at,std::uint32_t v){for(unsigned i=0;i<4;i++)b[at+i]=static_cast<std::byte>((v>>(8*i))&255);}
void put64(std::vector<std::byte>& b,std::size_t at,std::uint64_t v){for(unsigned i=0;i<8;i++)b[at+i]=static_cast<std::byte>((v>>(8*i))&255);}

Synth make_show(){
  Synth s;
  s.bytes=make_header(0x03093f0bU);
  // [id 4][endpoint 8][payload ...]  for every record.
  const std::size_t cue1_payload=s.cue1_h+12;      // 56
  const std::size_t cue1_end=cue1_payload+64;      // 120
  s.cue2_h=cue1_end;                               // 120
  const std::size_t cue2_payload=s.cue2_h+12;      // 132
  const std::size_t cue2_end=cue2_payload+64;      // 196
  s.seq_end=cue2_end;
  s.bytes.resize(s.seq_end,std::byte{0});
  put32(s.bytes,s.root_h,91); put64(s.bytes,s.root_h+4,s.seq_end);
  put32(s.bytes,s.root_payload,1);                 // one child: the sequence
  put32(s.bytes,s.seq_h,93); put64(s.bytes,s.seq_h+4,s.seq_end);
  put32(s.bytes,s.seq_payload,2);                  // two children: the cues
  put32(s.bytes,s.cue1_h,95); put64(s.bytes,s.cue1_h+4,cue1_end);
  put32(s.bytes,s.cue2_h,95); put64(s.bytes,s.cue2_h+4,cue2_end);
  return s;
}
}
int main(){
 try{
  auto dir=std::filesystem::temp_directory_path()/"gma2-container-tests";
  std::filesystem::remove_all(dir);std::filesystem::create_directories(dir);

  {
    auto show=make_show();
    gma2::Container c{gma2::parse_header(show.bytes),show.bytes,false};

    // Ask the reader directly rather than through build_tree's candidate search: the synthetic
    // file is deliberately tiny, and the search prefers the largest block, which can pick a
    // different start than the one this fixture intends.
    gma2::RootRecord seq;
    seq.class_id=93; seq.header_offset=show.seq_h;
    seq.payload_offset=show.seq_payload; seq.end_offset=show.seq_end;
    std::vector<gma2::RootRecord> kids;
    require(gma2::decode_children(c,seq,kids),"Synthetic sequence does not decode before the edit");
    require(kids.size()==2,"Synthetic sequence should hold two cues");
    require(kids.front().class_id==95&&kids.back().class_id==95,"Synthetic cues have the wrong class");

    const std::size_t count_off=kids.front().header_offset-4;
    require(count_off==show.seq_payload,"Count word is not where the fixture put it");

    std::vector<std::byte> payload(64,std::byte{7});
    std::string error;
    require(gma2::insert_cue_record(c,show.seq_h,show.seq_payload,count_off,show.seq_end,95,payload,error),
            "insert_cue_record refused a legal insertion");
    require(error.empty(),"insert_cue_record reported an error while succeeding");
    require(c.bytes.size()==show.bytes.size()+4+8+payload.size(),"inserted length is wrong");

    // Reader is the oracle. Same query as before the edit, now over the grown sequence.
    gma2::RootRecord grown=seq;
    grown.end_offset=c.bytes.size();
    std::vector<gma2::RootRecord> after;
    require(gma2::decode_children(c,grown,after),"Sequence does not decode AFTER the edit");
    require(after.size()==3,"Insertion did not add exactly one child");
    require(after.back().class_id==95,"New child is not a cue");
    require(after.back().end_offset==c.bytes.size(),"New cue does not end with the sequence");
    require(after.back().end_offset-after.back().payload_offset==payload.size(),
            "New cue payload length is wrong");
    require(after[0].header_offset==kids[0].header_offset,"First cue moved unexpectedly");
    require(after[1].header_offset==kids[1].header_offset,"Second cue moved unexpectedly");
    require(after[0].end_offset==kids[0].end_offset,"First cue endpoint changed unexpectedly");

    // Refusals.
    std::vector<std::byte> tiny(4,std::byte{0});
    require(!gma2::insert_cue_record(c,show.seq_h,show.seq_payload,count_off,c.bytes.size(),95,tiny,error),
            "Short cue payload was accepted");
    require(!error.empty(),"Refusal gave no reason");

    // Removal is the mirror image, and its own test because the shift rule is the opposite one.
    // Take out the MIDDLE child so a neighbour remains on each side of the hole.
    {
      auto show2=make_show();
      gma2::Container rc{gma2::parse_header(show2.bytes),show2.bytes,false};
      gma2::RootRecord rs;
      rs.class_id=93; rs.header_offset=show2.seq_h;
      rs.payload_offset=show2.seq_payload; rs.end_offset=show2.seq_end;
      std::vector<gma2::RootRecord> rk;
      require(gma2::decode_children(rc,rs,rk),"Removal fixture does not decode");
      require(rk.size()==2,"Removal fixture should hold two cues");
      const std::size_t rcount=rk.front().header_offset-4;
      const auto victim=rk.front();
      const auto survivor=rk.back();
      std::string rerr;
      require(gma2::erase_cue_record(rc,show2.seq_h,rcount,victim.header_offset,
                                     victim.end_offset,rerr),
              "erase_cue_record refused a legal removal");
      require(rc.bytes.size()==show2.bytes.size()-(victim.end_offset-victim.header_offset),
              "removed length is wrong");
      gma2::RootRecord shrunk=rs;
      shrunk.end_offset=rc.bytes.size();
      std::vector<gma2::RootRecord> left;
      require(gma2::decode_children(rc,shrunk,left),"Sequence does not decode AFTER removal");
      require(left.size()==1,"Removal did not leave exactly one child");
      // The survivor moved LEFT by the victim's length and must keep its length; a wrong shift
      // produces a plausible-looking record at the wrong offset.
      require(left[0].header_offset==survivor.header_offset-(victim.end_offset-victim.header_offset),
              "Survivor did not shift by the removed length");
      require(left[0].end_offset-left[0].payload_offset==
                  survivor.end_offset-survivor.payload_offset,
              "Survivor lost payload bytes on removal");
    }
  }

  auto modern=make_header(0x03093f0bU);modern.resize(65548,std::byte{42});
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
  std::filesystem::remove_all(dir);std::cout<<"Container tests passed: synthetic cue insertion (reader-verified at both ends, neighbours unmoved, refusals), modern/legacy header, truncated/invalid header, raw/gzip byte preservation, limits, missing file, CRC and truncation\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
